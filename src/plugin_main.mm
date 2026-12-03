#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <unistd.h>

#include "disco_bridge.h"
#include "hotkey_config.h"
#include "overlay_ui.h"

using namespace disco;

namespace {

NSTimer* g_initTimer = nil;
id g_keyMonitor = nil;
bool g_started = false;

void PerformLanguageSwitch(const std::string& targetLang) {
    if (!DiscoBridge::Instance().IsReady()) return;

    SwitchResult res = DiscoBridge::Instance().SwitchToLanguage(targetLang);
    if (res.busy) {
        OverlayUI::Instance().ShowToast(res.message, "请稍候");
        return;
    }
    if (res.ok) {
        if (res.alreadyCurrent) {
            OverlayUI::Instance().ShowToast(res.message, "当前已是该语言");
        } else {
            OverlayUI::Instance().ShowToast(res.message, "语言已切换");
        }
        OverlayUI::Instance().RefreshPanel();
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.55 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            OverlayUI::Instance().RefreshPanel();
        });
    } else {
        OverlayUI::Instance().ShowToast(res.message.empty() ? "切换失败" : res.message, "错误");
    }
}

void CycleLanguage(int delta) {
    auto langs = DiscoBridge::Instance().GetSupportedLanguages();
    auto order = ConfigManager::Instance().GetActiveCycleOrder(langs);
    if (order.empty()) {
        OverlayUI::Instance().ShowToast("未勾选任何循环语言", "按设置键勾选语言");
        return;
    }

    std::string cur = DiscoBridge::Instance().GetCurrentLanguageName();
    int curIdx = -1;
    for (size_t i = 0; i < order.size(); ++i) {
        if (order[i] == cur) {
            curIdx = static_cast<int>(i);
            break;
        }
    }

    int n = static_cast<int>(order.size());
    int nextIdx = 0;
    if (curIdx < 0) {
        nextIdx = (delta >= 0) ? 0 : (n - 1);
    } else {
        nextIdx = ((curIdx + delta) % n + n) % n;
    }

    PerformLanguageSwitch(order[nextIdx]);
}

NSEvent* HandleKeyDownEvent(NSEvent* event) {
    int32_t keyCode = static_cast<int32_t>(event.keyCode);
    uint32_t mods = NormalizeNSModifiers(event.modifierFlags);
    KeyCombo pressed{ keyCode, mods };

    // 1. Key recording mode inside Settings Panel
    if (OverlayUI::Instance().IsRecordingKey()) {
        if (event.isARepeat) return nil;
        if (IsModifierOnlyKeyCode(keyCode)) return nil;

        if (keyCode == kVK_Escape && mods == kModNone) {
            OverlayUI::Instance().CancelRecording();
            return nil;
        }
        if ((keyCode == kVK_Delete || keyCode == kVK_ForwardDelete) && mods == kModNone) {
            OverlayUI::Instance().CompleteRecording(KeyCombo{});
            return nil;
        }
        OverlayUI::Instance().CompleteRecording(pressed);
        return nil;
    }

    const auto& cfg = ConfigManager::Instance().Config();

    // 2. Toggle Settings Panel hotkey
    if (cfg.togglePanelKey.IsBound() && pressed == cfg.togglePanelKey) {
        if (!event.isARepeat) {
            dispatch_async(dispatch_get_main_queue(), ^{
                OverlayUI::Instance().ToggleSettingsPanel();
            });
        }
        return nil;
    }

    // 3. When Settings Panel is visible, Esc closes it; ignore other gameplay hotkeys
    if (OverlayUI::Instance().IsSettingsPanelVisible()) {
        if (keyCode == kVK_Escape && mods == kModNone && !event.isARepeat) {
            dispatch_async(dispatch_get_main_queue(), ^{
                OverlayUI::Instance().HideSettingsPanel();
            });
            return nil;
        }
        return event;
    }

    // 4. Match gameplay language hotkeys (cycle prev/next or direct language)
    bool matchedCyclePrev = (cfg.cyclePrevKey.IsBound() && pressed == cfg.cyclePrevKey);
    bool matchedCycleNext = (cfg.cycleNextKey.IsBound() && pressed == cfg.cycleNextKey);
    std::string matchedDirectLang;
    if (!matchedCyclePrev && !matchedCycleNext) {
        for (const auto& kv : cfg.languageHotkeys) {
            if (kv.second.IsBound() && pressed == kv.second) {
                matchedDirectLang = kv.first;
                break;
            }
        }
    }

    if (!matchedCyclePrev && !matchedCycleNext && matchedDirectLang.empty()) {
        return event;
    }

    // Avoid hijacking unmodified typing keys when player is typing in a save-name text field
    if (mods == kModNone && !IsFunctionKeyCode(keyCode)) {
        if (DiscoBridge::Instance().IsTypingInTextField()) {
            return event;
        }
    }

    if (!event.isARepeat) {
        if (matchedCyclePrev) {
            dispatch_async(dispatch_get_main_queue(), ^{ CycleLanguage(-1); });
        } else if (matchedCycleNext) {
            dispatch_async(dispatch_get_main_queue(), ^{ CycleLanguage(+1); });
        } else if (!matchedDirectLang.empty()) {
            std::string langCopy = matchedDirectLang;
            dispatch_async(dispatch_get_main_queue(), ^{ PerformLanguageSwitch(langCopy); });
        }
    }
    return nil;
}

void InstallKeyMonitor() {
    if (g_keyMonitor) return;
    g_keyMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                                         handler:^NSEvent*(NSEvent* event) {
        return HandleKeyDownEvent(event);
    }];
    LogInfo("Installed NSEvent local keydown monitor.");
}

void OnPollInit() {
    if (DiscoBridge::Instance().TryInitialize()) {
        [g_initTimer invalidate];
        g_initTimer = nil;

        auto langs = DiscoBridge::Instance().GetSupportedLanguages();
        ConfigManager::Instance().Load(langs);

        OverlayUI::Instance().SetOnSwitchRequested([](const std::string& lang) {
            PerformLanguageSwitch(lang);
        });

        InstallKeyMonitor();

        std::string panelKey = KeyComboToString(ConfigManager::Instance().Config().togglePanelKey);
        LogInfo("DiscoMultiLang plugin active! Toggle panel hotkey: " + panelKey);
        OverlayUI::Instance().ShowToast("多语言插件已就绪", "按 " + panelKey + " 打开快捷键设置");

        const char* selfTestEnv = getenv("DISCO_MULTILANG_SELFTEST");
        if (selfTestEnv && strcmp(selfTestEnv, "1") == 0) {
            LogInfo("[SELFTEST] Starting automated language switch verification...");
            const char* restoreEnv = getenv("DISCO_MULTILANG_SELFTEST_RESTORE");
            std::string restoreLang = (restoreEnv && restoreEnv[0] != '\0')
                ? std::string(restoreEnv)
                : DiscoBridge::Instance().GetCurrentLanguageName();

            std::vector<std::string> targets;
            for (const char* cand : { "Chinese", "English", "Arabic", "French" }) {
                for (const auto& l : langs) {
                    if (l.englishName == cand && l.englishName != restoreLang && targets.size() < 3) {
                        targets.push_back(l.englishName);
                        break;
                    }
                }
            }
            targets.push_back(restoreLang);

            __block size_t step = 0;
            __block bool allOk = true;
            __block std::shared_ptr<void(^)()> holder = std::make_shared<void(^)()>();
            *holder = ^{
                if (step >= targets.size()) {
                    LogInfo(allOk ? "[SELFTEST] RESULT: PASSED" : "[SELFTEST] RESULT: FAILED");
                    holder.reset();
                    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.8 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
                        [NSApp terminate:nil];
                        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
                            _exit(0);
                        });
                    });
                    return;
                }
                std::string tgt = targets[step++];
                SwitchResult r = DiscoBridge::Instance().SwitchToLanguage(tgt);
                LogInfo("[SELFTEST] SwitchToLanguage('" + tgt + "') -> ok=" + (r.ok ? "true" : "false") + " msg='" + r.message + "'");
                if (!r.ok) allOk = false;

                dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.2 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
                    std::string nowLang = DiscoBridge::Instance().GetCurrentLanguageName();
                    LogInfo("[SELFTEST] Verified GetCurrentLanguageName() == '" + nowLang + "' (expected '" + tgt + "')");
                    if (nowLang != tgt) allOk = false;
                    if (holder && *holder) {
                        (*holder)();
                    }
                });
            };
            // Wait 1.5s for main menu to settle before switching
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
                if (holder && *holder) {
                    (*holder)();
                }
            });
        }
    }
}

void StartPluginLifecycle() {
    if (g_started) return;
    g_started = true;

    // Only activate inside Disco Elysium process (avoid injecting into helper child processes if any)
    NSString* procName = [[NSProcessInfo processInfo] processName];
    if (!procName || ([procName rangeOfString:@"Disco" options:NSCaseInsensitiveSearch].location == NSNotFound &&
                      [procName rangeOfString:@"disco" options:NSCaseInsensitiveSearch].location == NSNotFound)) {
        return;
    }

    LogInfo("DiscoMultiLang dylib loaded into process: " + std::string([procName UTF8String]));

    g_initTimer = [NSTimer scheduledTimerWithTimeInterval:0.5
                                                  repeats:YES
                                                    block:^(NSTimer* _Nonnull timer) {
        OnPollInit();
    }];
}

} // namespace

__attribute__((constructor))
static void DiscoMultiLangEntry() {
    dispatch_async(dispatch_get_main_queue(), ^{
        StartPluginLifecycle();
    });
}
