#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include <MinHook.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include "disco_bridge.h"
#include "dx11_overlay.h"
#include "gamepad_input.h"
#include "hotkey_config.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace disco {

namespace {

constexpr UINT WM_DISCO_MAIN_TICK = WM_APP + 0x42;
constexpr UINT_PTR kMainTimerId = 0xD15C0;

enum class RecordMode {
    None,
    Keyboard,
    Gamepad,
};

enum class ActionKind {
    TogglePanel,
    HidePanel,
    SwitchLanguage,
    CycleLanguage,
    ToggleCycleLang,
    SelectAllCycle,
    SelectNoneCycle,
    SetShowToast,
    SetEnableGamepad,
    SetUiScale,
    StartRecordKey,
    StartRecordPad,
    ClearCurrentRecording,
    CancelRecording,
    ResetDefaults,
    OpenConfigDir,
};

struct PendingAction {
    ActionKind kind = ActionKind::TogglePanel;
    std::string strArg;
    std::string strArg2;
    int intArg = 0;
    bool boolArg = false;
    float floatArg = 0.0f;
};

struct UiSnapshot {
    bool ready = false;
    bool panelVisible = false;
    std::string currentLanguage;
    std::vector<LanguageInfo> languages;
    PluginConfig config;

    RecordMode recordMode = RecordMode::None;
    std::string recordTargetId;
    std::string recordTargetLabel;
    uint32_t recordHeldPadMask = 0;

    std::string statusMessage;

    std::string toastTitle;
    std::string toastSubtitle;
    std::chrono::steady_clock::time_point toastStart;
    bool toastActive = false;
};

std::mutex g_uiMutex;
UiSnapshot g_ui;
std::vector<PendingAction> g_pendingActions;

std::atomic<bool> g_running{ false };
std::atomic<bool> g_hooksInstalled{ false };

HWND g_gameHwnd = nullptr;
WNDPROC g_origWndProc = nullptr;
ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;
ID3D11RenderTargetView* g_mainRtv = nullptr;
bool g_imguiInitialized = false;

using Fn_Present = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT);
using Fn_ResizeBuffers = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
Fn_Present g_origPresent = nullptr;
Fn_ResizeBuffers g_origResizeBuffers = nullptr;

std::chrono::steady_clock::time_point g_lastInitTry;
std::chrono::steady_clock::time_point g_refreshCurrentAt;
bool g_needDelayedRefresh = false;

void PostMainTick() {
    if (g_gameHwnd) {
        PostMessageW(g_gameHwnd, WM_DISCO_MAIN_TICK, 0, 0);
    }
}

void EnqueueAction(PendingAction act) {
    {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        g_pendingActions.push_back(std::move(act));
    }
    PostMainTick();
}

void ShowToastLocked(const std::string& title, const std::string& subtitle) {
    if (!g_ui.config.showToast) return;
    g_ui.toastTitle = title;
    g_ui.toastSubtitle = subtitle.empty() ? u8"当前语言" : subtitle;
    g_ui.toastStart = std::chrono::steady_clock::now();
    g_ui.toastActive = true;
}

void SyncUiSnapshotFromMainThread() {
    std::lock_guard<std::mutex> lock(g_uiMutex);
    g_ui.ready = DiscoBridge::Instance().IsReady();
    if (g_ui.ready) {
        g_ui.currentLanguage = DiscoBridge::Instance().GetCurrentLanguageName();
        g_ui.languages = DiscoBridge::Instance().GetSupportedLanguages();
        g_ui.config = ConfigManager::Instance().Config();
    }
}

void PerformSwitchOnMainThread(const std::string& targetLang) {
    if (!DiscoBridge::Instance().IsReady()) return;

    SwitchResult res = DiscoBridge::Instance().SwitchToLanguage(targetLang);
    std::lock_guard<std::mutex> lock(g_uiMutex);
    if (res.busy) {
        ShowToastLocked(res.message, u8"请稍候");
        return;
    }
    if (res.ok) {
        if (res.alreadyCurrent) {
            ShowToastLocked(res.message, u8"当前已是该语言");
        } else {
            ShowToastLocked(res.message, u8"语言已切换");
            g_ui.currentLanguage = targetLang;
            g_refreshCurrentAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(550);
            g_needDelayedRefresh = true;
        }
    } else {
        ShowToastLocked(res.message.empty() ? u8"切换失败" : res.message, u8"错误");
    }
}

void PerformCycleOnMainThread(int delta) {
    if (!DiscoBridge::Instance().IsReady()) return;

    auto langs = DiscoBridge::Instance().GetSupportedLanguages();
    auto order = ConfigManager::Instance().GetActiveCycleOrder(langs);
    if (order.empty()) {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        ShowToastLocked(u8"未勾选任何循环语言", u8"打开设置面板勾选语言");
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
    int nextIdx = (curIdx < 0) ? ((delta >= 0) ? 0 : (n - 1)) : (((curIdx + delta) % n + n) % n);
    PerformSwitchOnMainThread(order[nextIdx]);
}

void ProcessPendingActionsOnMainThread() {
    std::vector<PendingAction> actions;
    {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        actions.swap(g_pendingActions);
    }

    for (const auto& act : actions) {
        switch (act.kind) {
            case ActionKind::TogglePanel: {
                std::lock_guard<std::mutex> lock(g_uiMutex);
                g_ui.panelVisible = !g_ui.panelVisible;
                if (!g_ui.panelVisible) {
                    g_ui.recordMode = RecordMode::None;
                    GamepadInput::Instance().CancelRecording();
                } else if (DiscoBridge::Instance().IsReady()) {
                    g_ui.currentLanguage = DiscoBridge::Instance().GetCurrentLanguageName();
                    g_ui.languages = DiscoBridge::Instance().GetSupportedLanguages();
                    g_ui.config = ConfigManager::Instance().Config();
                }
                break;
            }
            case ActionKind::HidePanel: {
                std::lock_guard<std::mutex> lock(g_uiMutex);
                g_ui.panelVisible = false;
                g_ui.recordMode = RecordMode::None;
                GamepadInput::Instance().CancelRecording();
                break;
            }
            case ActionKind::SwitchLanguage:
                PerformSwitchOnMainThread(act.strArg);
                break;
            case ActionKind::CycleLanguage:
                PerformCycleOnMainThread(act.intArg);
                break;
            case ActionKind::ToggleCycleLang: {
                auto& set = ConfigManager::Instance().Config().cycleLanguages;
                if (act.boolArg) set.insert(act.strArg);
                else set.erase(act.strArg);
                ConfigManager::Instance().Save();
                SyncUiSnapshotFromMainThread();
                break;
            }
            case ActionKind::SelectAllCycle: {
                auto langs = DiscoBridge::Instance().GetSupportedLanguages();
                auto& set = ConfigManager::Instance().Config().cycleLanguages;
                set.clear();
                for (const auto& l : langs) set.insert(l.englishName);
                ConfigManager::Instance().Save();
                SyncUiSnapshotFromMainThread();
                break;
            }
            case ActionKind::SelectNoneCycle: {
                ConfigManager::Instance().Config().cycleLanguages.clear();
                ConfigManager::Instance().Save();
                SyncUiSnapshotFromMainThread();
                break;
            }
            case ActionKind::SetShowToast: {
                ConfigManager::Instance().Config().showToast = act.boolArg;
                ConfigManager::Instance().Save();
                SyncUiSnapshotFromMainThread();
                break;
            }
            case ActionKind::SetEnableGamepad: {
                ConfigManager::Instance().Config().enableGamepad = act.boolArg;
                ConfigManager::Instance().Save();
                SyncUiSnapshotFromMainThread();
                break;
            }
            case ActionKind::SetUiScale: {
                ConfigManager::Instance().Config().uiScale = act.floatArg;
                ConfigManager::Instance().Save();
                SyncUiSnapshotFromMainThread();
                break;
            }
            case ActionKind::StartRecordKey: {
                std::lock_guard<std::mutex> lock(g_uiMutex);
                GamepadInput::Instance().CancelRecording();
                g_ui.recordMode = RecordMode::Keyboard;
                g_ui.recordTargetId = act.strArg;
                g_ui.recordTargetLabel = act.strArg2;
                g_ui.statusMessage.clear();
                break;
            }
            case ActionKind::StartRecordPad: {
                std::lock_guard<std::mutex> lock(g_uiMutex);
                g_ui.recordMode = RecordMode::Gamepad;
                g_ui.recordTargetId = act.strArg;
                g_ui.recordTargetLabel = act.strArg2;
                g_ui.recordHeldPadMask = 0;
                g_ui.statusMessage.clear();
                GamepadInput::Instance().BeginRecording();
                break;
            }
            case ActionKind::ClearCurrentRecording: {
                RecordMode mode;
                std::string tid, tlabel;
                {
                    std::lock_guard<std::mutex> lock(g_uiMutex);
                    mode = g_ui.recordMode;
                    tid = g_ui.recordTargetId;
                    tlabel = g_ui.recordTargetLabel;
                    g_ui.recordMode = RecordMode::None;
                    g_ui.recordTargetId.clear();
                    g_ui.recordTargetLabel.clear();
                }
                GamepadInput::Instance().CancelRecording();
                auto langs = DiscoBridge::Instance().GetSupportedLanguages();
                if (mode == RecordMode::Keyboard && !tid.empty()) {
                    ConfigManager::Instance().SetKeyBinding(tid, KeyCombo{}, langs);
                } else if (mode == RecordMode::Gamepad && !tid.empty()) {
                    ConfigManager::Instance().SetGamepadBinding(tid, GamepadCombo{}, langs);
                }
                {
                    std::lock_guard<std::mutex> lock(g_uiMutex);
                    g_ui.config = ConfigManager::Instance().Config();
                    g_ui.statusMessage = std::string(u8"已清除「") + tlabel + u8"」的绑定";
                }
                break;
            }
            case ActionKind::CancelRecording: {
                GamepadInput::Instance().CancelRecording();
                std::lock_guard<std::mutex> lock(g_uiMutex);
                g_ui.recordMode = RecordMode::None;
                g_ui.recordTargetId.clear();
                g_ui.recordTargetLabel.clear();
                g_ui.statusMessage = u8"已取消录制";
                break;
            }
            case ActionKind::ResetDefaults: {
                GamepadInput::Instance().CancelRecording();
                ConfigManager::Instance().ResetDefaults(DiscoBridge::Instance().GetSupportedLanguages());
                std::lock_guard<std::mutex> lock(g_uiMutex);
                g_ui.recordMode = RecordMode::None;
                g_ui.config = ConfigManager::Instance().Config();
                g_ui.statusMessage = u8"已恢复默认键盘与手柄配置";
                break;
            }
            case ActionKind::OpenConfigDir: {
                std::wstring dir = GetSupportDirPathWide();
                ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                break;
            }
        }
    }
}

void OnMainThreadTimerTick() {
    auto now = std::chrono::steady_clock::now();

    if (!DiscoBridge::Instance().IsReady()) {
        if (now - g_lastInitTry >= std::chrono::milliseconds(500)) {
            g_lastInitTry = now;
            if (DiscoBridge::Instance().TryInitialize()) {
                auto langs = DiscoBridge::Instance().GetSupportedLanguages();
                ConfigManager::Instance().Load(langs);
                GamepadInput::Instance().Initialize();

                std::lock_guard<std::mutex> lock(g_uiMutex);
                g_ui.ready = true;
                g_ui.currentLanguage = DiscoBridge::Instance().GetCurrentLanguageName();
                g_ui.languages = langs;
                g_ui.config = ConfigManager::Instance().Config();
                std::string k = KeyComboToString(g_ui.config.togglePanelKey);
                ShowToastLocked(u8"多语言插件已就绪", std::string(u8"按 ") + k + u8" 或手柄组合键打开设置");
                LogInfo("Windows/Proton DiscoMultiLang active! Panel hotkey: " + k);
            }
        }
        return;
    }

    ProcessPendingActionsOnMainThread();

    if (g_needDelayedRefresh && now >= g_refreshCurrentAt) {
        g_needDelayedRefresh = false;
        std::lock_guard<std::mutex> lock(g_uiMutex);
        g_ui.currentLanguage = DiscoBridge::Instance().GetCurrentLanguageName();
    }

    // Poll XInput gamepad recording or gameplay chord actions
    RecordMode recMode = RecordMode::None;
    bool panelVis = false;
    {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        recMode = g_ui.recordMode;
        panelVis = g_ui.panelVisible;
    }

    if (recMode == RecordMode::Gamepad) {
        GamepadCombo recorded{};
        uint32_t heldNow = 0;
        if (GamepadInput::Instance().PollRecording(recorded, heldNow)) {
            std::string tid, tlabel;
            {
                std::lock_guard<std::mutex> lock(g_uiMutex);
                tid = g_ui.recordTargetId;
                tlabel = g_ui.recordTargetLabel;
                g_ui.recordMode = RecordMode::None;
                g_ui.recordTargetId.clear();
                g_ui.recordTargetLabel.clear();
                g_ui.recordHeldPadMask = 0;
            }
            auto langs = DiscoBridge::Instance().GetSupportedLanguages();
            std::string conflict = ConfigManager::Instance().SetGamepadBinding(tid, recorded, langs);
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_ui.config = ConfigManager::Instance().Config();
            if (!conflict.empty()) {
                g_ui.statusMessage = std::string(u8"已绑定手柄 ") + GamepadComboToString(recorded) +
                                     u8" →「" + tlabel + u8"」（已自动解除「" + conflict + u8"」的冲突）";
            } else {
                g_ui.statusMessage = std::string(u8"已绑定手柄 ") + GamepadComboToString(recorded) +
                                     u8" →「" + tlabel + u8"」";
            }
        } else {
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_ui.recordHeldPadMask = heldNow;
        }
        return;
    }

    GamepadAction gact = GamepadInput::Instance().PollAction(ConfigManager::Instance().Config(), panelVis);
    switch (gact.type) {
        case GamepadActionType::TogglePanel: {
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_ui.panelVisible = !g_ui.panelVisible;
            if (g_ui.panelVisible) {
                g_ui.currentLanguage = DiscoBridge::Instance().GetCurrentLanguageName();
                g_ui.languages = DiscoBridge::Instance().GetSupportedLanguages();
                g_ui.config = ConfigManager::Instance().Config();
            }
            break;
        }
        case GamepadActionType::CyclePrev:
            PerformCycleOnMainThread(-1);
            break;
        case GamepadActionType::CycleNext:
            PerformCycleOnMainThread(+1);
            break;
        case GamepadActionType::DirectLanguage:
            PerformSwitchOnMainThread(gact.languageName);
            break;
        case GamepadActionType::None:
            break;
    }
}

bool HandleKeyDownOnMainThread(WPARAM wParam, LPARAM lParam) {
    if (!DiscoBridge::Instance().IsReady()) return false;

    int32_t vk = static_cast<int32_t>(wParam);
    bool isRepeat = ((lParam & (1LL << 30)) != 0);
    uint32_t mods = GetCurrentWinModifiers();
    KeyCombo pressed{ vk, mods };

    RecordMode recMode = RecordMode::None;
    bool panelVis = false;
    std::string recTid, recLabel;
    {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        recMode = g_ui.recordMode;
        panelVis = g_ui.panelVisible;
        recTid = g_ui.recordTargetId;
        recLabel = g_ui.recordTargetLabel;
    }

    // 1. Active recording mode
    if (recMode != RecordMode::None) {
        if (isRepeat) return true;
        if (IsModifierOnlyVK(vk)) return true;

        if (vk == VK_ESCAPE && mods == kModNone) {
            GamepadInput::Instance().CancelRecording();
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_ui.recordMode = RecordMode::None;
            g_ui.statusMessage = u8"已取消录制";
            return true;
        }
        if ((vk == VK_DELETE || vk == VK_BACK) && mods == kModNone) {
            GamepadInput::Instance().CancelRecording();
            auto langs = DiscoBridge::Instance().GetSupportedLanguages();
            if (recMode == RecordMode::Keyboard) {
                ConfigManager::Instance().SetKeyBinding(recTid, KeyCombo{}, langs);
            } else {
                ConfigManager::Instance().SetGamepadBinding(recTid, GamepadCombo{}, langs);
            }
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_ui.recordMode = RecordMode::None;
            g_ui.config = ConfigManager::Instance().Config();
            g_ui.statusMessage = std::string(u8"已清除「") + recLabel + u8"」的绑定";
            return true;
        }
        if (recMode == RecordMode::Keyboard) {
            auto langs = DiscoBridge::Instance().GetSupportedLanguages();
            std::string conflict = ConfigManager::Instance().SetKeyBinding(recTid, pressed, langs);
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_ui.recordMode = RecordMode::None;
            g_ui.config = ConfigManager::Instance().Config();
            if (!conflict.empty()) {
                g_ui.statusMessage = std::string(u8"已绑定 ") + KeyComboToString(pressed) +
                                     u8" →「" + recLabel + u8"」（已自动解除「" + conflict + u8"」的冲突）";
            } else {
                g_ui.statusMessage = std::string(u8"已绑定 ") + KeyComboToString(pressed) +
                                     u8" →「" + recLabel + u8"」";
            }
            return true;
        }
        return true;
    }

    const auto& cfg = ConfigManager::Instance().Config();

    // 2. Toggle panel hotkey
    if (cfg.togglePanelKey.IsBound() && pressed == cfg.togglePanelKey) {
        if (!isRepeat) {
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_ui.panelVisible = !g_ui.panelVisible;
            if (g_ui.panelVisible) {
                g_ui.currentLanguage = DiscoBridge::Instance().GetCurrentLanguageName();
                g_ui.languages = DiscoBridge::Instance().GetSupportedLanguages();
                g_ui.config = ConfigManager::Instance().Config();
            }
        }
        return true;
    }

    // 3. Esc closes panel
    if (panelVis) {
        if (vk == VK_ESCAPE && mods == kModNone && !isRepeat) {
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_ui.panelVisible = false;
            return true;
        }
        return false;
    }

    // 4. Gameplay language hotkeys
    bool matchedPrev = (cfg.cyclePrevKey.IsBound() && pressed == cfg.cyclePrevKey);
    bool matchedNext = (cfg.cycleNextKey.IsBound() && pressed == cfg.cycleNextKey);
    std::string matchedLang;
    if (!matchedPrev && !matchedNext) {
        for (const auto& kv : cfg.languageHotkeys) {
            if (kv.second.IsBound() && pressed == kv.second) {
                matchedLang = kv.first;
                break;
            }
        }
    }

    if (!matchedPrev && !matchedNext && matchedLang.empty()) {
        return false;
    }

    // Avoid hijacking unmodified character keys when typing in a save box
    if (mods == kModNone && !IsFunctionVK(vk)) {
        if (DiscoBridge::Instance().IsTypingInTextField()) {
            return false;
        }
    }

    if (!isRepeat) {
        if (matchedPrev) PerformCycleOnMainThread(-1);
        else if (matchedNext) PerformCycleOnMainThread(+1);
        else if (!matchedLang.empty()) PerformSwitchOnMainThread(matchedLang);
    }
    return true;
}

LRESULT CALLBACK HookedWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_TIMER && wParam == kMainTimerId) {
        OnMainThreadTimerTick();
        return 0;
    }
    if (msg == WM_DISCO_MAIN_TICK) {
        ProcessPendingActionsOnMainThread();
        return 0;
    }
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) {
        if (HandleKeyDownOnMainThread(wParam, lParam)) {
            return 0;
        }
    }

    bool panelVis = false;
    {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        panelVis = g_ui.panelVisible;
    }

    if (panelVis && g_imguiInitialized) {
        ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
        // Block mouse/keyboard input from leaking into the game world while settings panel is open
        switch (msg) {
            case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
            case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MOUSEWHEEL:
            case WM_MOUSEHWHEEL: case WM_KEYDOWN: case WM_KEYUP:
            case WM_SYSKEYDOWN: case WM_SYSKEYUP: case WM_CHAR:
                return 0;
            default:
                break;
        }
    }

    return CallWindowProcW(g_origWndProc, hWnd, msg, wParam, lParam);
}

bool FileExists(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

void LoadUnicodeFonts(ImGuiIO& io) {
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
    static const ImWchar kExtraRanges[] = {
        0x0100, 0x024F, // Latin Extended-A/B (Polish, Turkish, etc.)
        0x0400, 0x04FF, // Cyrillic (Russian)
        0x2000, 0x206F, // Punctuation
        0x2190, 0x21FF, // Arrows
        0x25A0, 0x25FF, // Geometric shapes
        0x3000, 0x303F, // CJK Symbols
        0,
    };
    builder.AddRanges(kExtraRanges);

    // Add every exact CJK/Korean/Japanese character used in UI labels & game language names
    builder.AddText(
        u8"极乐迪斯科多语言快捷键设置快速切换当前使用中点击任意按钮开始录制取消清除绑定"
        u8"呼出隐藏本面板循环上一个下一个所有支持的勾加入直达键全选不显示右上角提示启用"
        u8"原生手柄组合配置目录恢复默认关闭未请按新释放确认完成冲突已自动解除正在请稍候"
        u8"游戏尚未初始化目标为空无法获取资源管理器失败错误已是该打开打开设置插件就绪"
        u8"原版双语保持可用自动保存键盘测试切换中简体中文繁體中文日本語한국어界面缩放"
    );

    static ImVector<ImWchar> ranges;
    ranges.clear();
    builder.BuildRanges(&ranges);

    // 1. Prefer fonts that already contain clean Latin + CJK (Windows & SteamOS/Proton Z:\)
    const char* cjkCandidates[] = {
        "C:\\Windows\\Fonts\\msyh.ttc",
        "C:\\Windows\\Fonts\\msyh.ttf",
        "C:\\Windows\\Fonts\\simhei.ttf",
        "C:\\Windows\\Fonts\\YuGothM.ttc",
        "C:\\Windows\\Fonts\\meiryo.ttc",
        "Z:\\usr\\share\\fonts\\noto-cjk\\NotoSansCJK-Regular.ttc",
        "Z:\\usr\\share\\fonts\\opentype\\noto\\NotoSansCJK-Regular.ttc",
        "Z:\\usr\\share\\fonts\\noto\\NotoSansSC-Regular.otf",
        "Z:\\usr\\share\\fonts\\wenquanyi\\wqy-microhei\\wqy-microhei.ttc",
        "Z:\\usr\\share\\fonts\\wqy-microhei\\wqy-microhei.ttc",
    };

    const char* latinCandidates[] = {
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\arial.ttf",
        "Z:\\usr\\share\\fonts\\noto\\NotoSans-Regular.ttf",
        "Z:\\usr\\share\\fonts\\TTF\\DejaVuSans.ttf",
        "Z:\\usr\\share\\fonts\\truetype\\dejavu\\DejaVuSans.ttf",
        "C:\\windows\\Fonts\\arial.ttf",
    };

    const char* koreanCandidates[] = {
        "C:\\Windows\\Fonts\\malgun.ttf",
        "Z:\\usr\\share\\fonts\\noto-cjk\\NotoSansCJK-Regular.ttc",
    };

    constexpr float kBaseFontPx = 36.0f;
    ImFont* baseFont = nullptr;
    for (const char* p : latinCandidates) {
        if (FileExists(p)) {
            baseFont = io.Fonts->AddFontFromFileTTF(p, kBaseFontPx, nullptr, ranges.Data);
            if (baseFont) {
                LogInfo(std::string("Loaded base UI font (36px HiDPI): ") + p);
                break;
            }
        }
    }

    for (const char* p : cjkCandidates) {
        if (FileExists(p)) {
            ImFontConfig cfg;
            cfg.MergeMode = (baseFont != nullptr);
            ImFont* f = io.Fonts->AddFontFromFileTTF(p, kBaseFontPx, &cfg, ranges.Data);
            if (f) {
                if (!baseFont) baseFont = f;
                LogInfo(std::string("Loaded CJK UI font (36px HiDPI): ") + p);
                break;
            }
        }
    }

    for (const char* p : koreanCandidates) {
        if (FileExists(p)) {
            ImFontConfig cfg;
            cfg.MergeMode = (baseFont != nullptr);
            ImFont* f = io.Fonts->AddFontFromFileTTF(p, kBaseFontPx, &cfg, ranges.Data);
            if (f) {
                LogInfo(std::string("Loaded Korean UI font (36px HiDPI): ") + p);
                break;
            }
        }
    }

    if (!baseFont) {
        io.Fonts->AddFontDefault();
        LogInfo("Using ImGui default fallback font.");
    }
    io.Fonts->Build();
}

float g_appliedScale = -1.0f;
bool g_recenterPanel = false;

float GetWindowDpiScale(HWND hwnd) {
    using Fn_GetDpiForWindow = UINT(WINAPI*)(HWND);
    static Fn_GetDpiForWindow pGetDpiForWindow = []() -> Fn_GetDpiForWindow {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        return u32 ? reinterpret_cast<Fn_GetDpiForWindow>(GetProcAddress(u32, "GetDpiForWindow")) : nullptr;
    }();
    if (pGetDpiForWindow && hwnd) {
        UINT dpi = pGetDpiForWindow(hwnd);
        if (dpi >= 96 && dpi <= 480) {
            return static_cast<float>(dpi) / 96.0f;
        }
    }
    return 1.0f;
}

float ComputeEffectiveScale(float configuredScale, HWND hwnd, ImVec2 displaySize) {
    float scale = configuredScale;
    if (scale <= 0.01f) {
        float dpiScale = GetWindowDpiScale(hwnd);
        float resScale = (displaySize.y > 0.0f) ? (displaySize.y / 1080.0f) : 1.0f;
        scale = std::max(dpiScale, resScale);
        scale = std::round(scale * 4.0f) / 4.0f;
        float maxFit = (displaySize.y > 0.0f) ? std::max(1.0f, (displaySize.y - 40.0f) / 640.0f) : 2.5f;
        scale = std::clamp(scale, 1.0f, std::min(2.5f, maxFit));
    } else {
        scale = std::clamp(scale, 0.75f, 3.0f);
    }
    return scale;
}

void ApplyDiscoTheme(float scale) {
    ImGuiStyle& st = ImGui::GetStyle();
    st = ImGuiStyle();
    st.WindowRounding = 8.0f;
    st.FrameRounding = 5.0f;
    st.ChildRounding = 6.0f;
    st.PopupRounding = 6.0f;
    st.ScrollbarRounding = 6.0f;
    st.GrabRounding = 4.0f;
    st.WindowBorderSize = 1.0f;
    st.FrameBorderSize = 1.0f;
    st.WindowPadding = ImVec2(16, 14);
    st.FramePadding = ImVec2(10, 5);
    st.ItemSpacing = ImVec2(8, 7);

    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg]         = ImVec4(0.09f, 0.10f, 0.12f, 0.95f);
    c[ImGuiCol_ChildBg]          = ImVec4(0.13f, 0.14f, 0.17f, 0.92f);
    c[ImGuiCol_Border]           = ImVec4(0.32f, 0.34f, 0.38f, 0.70f);
    c[ImGuiCol_TitleBg]          = ImVec4(0.08f, 0.09f, 0.11f, 0.98f);
    c[ImGuiCol_TitleBgActive]    = ImVec4(0.14f, 0.12f, 0.09f, 0.98f);
    c[ImGuiCol_Text]             = ImVec4(0.94f, 0.93f, 0.90f, 1.00f);
    c[ImGuiCol_TextDisabled]     = ImVec4(0.58f, 0.60f, 0.65f, 1.00f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.17f, 0.18f, 0.22f, 1.00f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.24f, 0.25f, 0.30f, 1.00f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.35f, 0.25f, 0.11f, 1.00f);
    c[ImGuiCol_Button]           = ImVec4(0.18f, 0.20f, 0.24f, 1.00f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.29f, 0.24f, 0.15f, 1.00f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.45f, 0.32f, 0.12f, 1.00f);
    c[ImGuiCol_CheckMark]        = ImVec4(0.86f, 0.62f, 0.26f, 1.00f);
    c[ImGuiCol_Header]           = ImVec4(0.24f, 0.20f, 0.13f, 0.95f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.34f, 0.26f, 0.14f, 0.95f);
    c[ImGuiCol_HeaderActive]     = ImVec4(0.45f, 0.32f, 0.12f, 1.00f);
    c[ImGuiCol_Separator]        = ImVec4(0.30f, 0.31f, 0.35f, 0.60f);

    st.ScaleAllSizes(scale);
    ImGui::GetIO().FontGlobalScale = scale / 2.0f;
    g_appliedScale = scale;
    g_recenterPanel = true;
}

void CreateRenderTarget(IDXGISwapChain* pSwapChain) {
    if (g_mainRtv) return;
    ID3D11Texture2D* backBuffer = nullptr;
    if (SUCCEEDED(pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer))) && backBuffer) {
        g_device->CreateRenderTargetView(backBuffer, nullptr, &g_mainRtv);
        backBuffer->Release();
    }
}

void CleanupRenderTarget() {
    if (g_mainRtv) {
        g_mainRtv->Release();
        g_mainRtv = nullptr;
    }
}

void RenderToast(const UiSnapshot& snap, float S) {
    if (!snap.toastActive) return;

    auto now = std::chrono::steady_clock::now();
    float elapsed = std::chrono::duration<float>(now - snap.toastStart).count();
    constexpr float kFadeIn = 0.14f;
    constexpr float kHold = 1.60f;
    constexpr float kFadeOut = 0.35f;
    float total = kFadeIn + kHold + kFadeOut;
    if (elapsed >= total) {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        if (g_ui.toastStart == snap.toastStart) {
            g_ui.toastActive = false;
        }
        return;
    }

    float alpha = 1.0f;
    if (elapsed < kFadeIn) alpha = elapsed / kFadeIn;
    else if (elapsed > kFadeIn + kHold) alpha = 1.0f - (elapsed - kFadeIn - kHold) / kFadeOut;
    alpha = std::clamp(alpha, 0.0f, 1.0f);

    ImGuiIO& io = ImGui::GetIO();
    float w = 280.0f * S;
    float h = 66.0f * S;
    float margin = 24.0f * S;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - w - margin, margin), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.90f * alpha);

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.86f, 0.62f, 0.26f, 0.80f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##DiscoToast", nullptr, flags)) {
        ImGui::TextColored(ImVec4(0.86f, 0.62f, 0.26f, 1.0f), "%s", snap.toastSubtitle.c_str());
        ImGui::TextUnformatted(snap.toastTitle.c_str());
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void RenderSettingsPanel(const UiSnapshot& snap, float S) {
    if (!snap.panelVisible) return;

    ImGuiIO& io = ImGui::GetIO();
    float pad = 24.0f;
    float maxW = std::max(460.0f, io.DisplaySize.x - pad * 2.0f);
    float maxH = std::max(380.0f, io.DisplaySize.y - pad * 2.0f);
    float winW = std::min((snap.config.enableGamepad ? 760.0f : 620.0f) * S, maxW);
    float winH = std::min(620.0f * S, maxH);

    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGuiCond posCond = g_recenterPanel ? ImGuiCond_Always : ImGuiCond_Appearing;
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - winW) * 0.5f, (io.DisplaySize.y - winH) * 0.5f), posCond);
    g_recenterPanel = false;

    bool open = true;
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin(u8"极乐迪斯科 · 多语言快捷键设置###DiscoSettings", &open, flags)) {
        const ImVec4 kAmber(0.86f, 0.62f, 0.26f, 1.0f);
        const ImVec4 kMuted(0.60f, 0.62f, 0.67f, 1.0f);
        const ImVec4 kRecBg(0.45f, 0.29f, 0.09f, 1.0f);

        // Header line: current language + UI Scale selector
        std::string curDisp = snap.currentLanguage.empty() ? u8"—" : snap.currentLanguage;
        for (const auto& l : snap.languages) {
            if (l.englishName == snap.currentLanguage) {
                curDisp = l.displayName;
                break;
            }
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kAmber, u8"当前语言: %s", curDisp.c_str());

        struct ScaleOpt { const char* label; float value; };
        static const ScaleOpt kScaleOpts[] = {
            { u8"自动", 0.0f },
            { "100%",   1.0f },
            { "125%",   1.25f },
            { "150%",   1.5f },
            { "175%",   1.75f },
            { "200%",   2.0f },
            { "250%",   2.5f },
        };
        int curScaleIdx = 0;
        for (int i = 0; i < static_cast<int>(sizeof(kScaleOpts) / sizeof(kScaleOpts[0])); ++i) {
            if (std::fabs(snap.config.uiScale - kScaleOpts[i].value) < 0.05f) {
                curScaleIdx = i;
                break;
            }
        }
        char curScalePreview[32];
        if (curScaleIdx == 0) {
            snprintf(curScalePreview, sizeof(curScalePreview), u8"自动 (%d%%)", static_cast<int>(std::round(S * 100.0f)));
        } else {
            snprintf(curScalePreview, sizeof(curScalePreview), "%s", kScaleOpts[curScaleIdx].label);
        }

        float scaleGroupW = 190.0f * S;
        float rightEdge = ImGui::GetWindowContentRegionMax().x;
        if (rightEdge > scaleGroupW + 180.0f * S) {
            ImGui::SameLine(rightEdge - scaleGroupW);
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kMuted, u8"缩放:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(128.0f * S);
        if (ImGui::BeginCombo("##UiScale", curScalePreview)) {
            for (int i = 0; i < static_cast<int>(sizeof(kScaleOpts) / sizeof(kScaleOpts[0])); ++i) {
                bool sel = (i == curScaleIdx);
                if (ImGui::Selectable(kScaleOpts[i].label, sel)) {
                    PendingAction a;
                    a.kind = ActionKind::SetUiScale;
                    a.floatArg = kScaleOpts[i].value;
                    EnqueueAction(std::move(a));
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        // Status / Recording banner
        if (snap.recordMode != RecordMode::None) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.24f, 0.17f, 0.07f, 0.95f));
            if (ImGui::BeginChild("##RecBanner", ImVec2(0, 44.0f * S), true)) {
                if (snap.recordMode == RecordMode::Keyboard) {
                    ImGui::TextColored(kAmber, u8"正在录制「%s」键盘快捷键 — 请按下新键（Esc 取消，Delete 清除）",
                                       snap.recordTargetLabel.c_str());
                } else {
                    std::string held = snap.recordHeldPadMask
                        ? GamepadComboToString(GamepadCombo{ snap.recordHeldPadMask })
                        : u8"请按住并松开手柄按键/组合键…";
                    ImGui::TextColored(kAmber, u8"正在录制「%s」手柄快捷键: %s",
                                       snap.recordTargetLabel.c_str(), held.c_str());
                }
                ImGui::SameLine(std::max(10.0f, ImGui::GetWindowContentRegionMax().x - 148.0f * S));
                if (ImGui::SmallButton(u8"清除绑定")) {
                    EnqueueAction({ ActionKind::ClearCurrentRecording });
                }
                ImGui::SameLine();
                if (ImGui::SmallButton(u8"取消")) {
                    EnqueueAction({ ActionKind::CancelRecording });
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        } else if (!snap.statusMessage.empty()) {
            ImGui::TextColored(kAmber, "%s", snap.statusMessage.c_str());
        } else {
            ImGui::TextColored(kMuted, u8"点击任意按钮录制快捷键 · Esc 取消 · Delete 清除绑定");
        }

        ImGui::Separator();

        // Global Controls Table
        auto renderKeyBtn = [&](const char* id, const std::string& targetId, const std::string& label, const KeyCombo& combo) {
            bool isRec = (snap.recordMode == RecordMode::Keyboard && snap.recordTargetId == targetId);
            if (isRec) ImGui::PushStyleColor(ImGuiCol_Button, kRecBg);
            std::string txt = isRec ? u8"请按键…" : KeyComboToString(combo);
            ImGui::PushID(id);
            if (ImGui::Button(txt.c_str(), ImVec2(126.0f * S, 26.0f * S))) {
                EnqueueAction({ ActionKind::StartRecordKey, targetId, label });
            }
            ImGui::PopID();
            if (isRec) ImGui::PopStyleColor();
        };

        auto renderPadBtn = [&](const char* id, const std::string& targetId, const std::string& label, const GamepadCombo& combo) {
            bool isRec = (snap.recordMode == RecordMode::Gamepad && snap.recordTargetId == targetId);
            if (isRec) ImGui::PushStyleColor(ImGuiCol_Button, kRecBg);
            std::string txt = isRec ? u8"按手柄键…" : GamepadComboToString(combo);
            ImGui::PushID(id);
            if (ImGui::Button(txt.c_str(), ImVec2(142.0f * S, 26.0f * S))) {
                EnqueueAction({ ActionKind::StartRecordPad, targetId, label });
            }
            ImGui::PopID();
            if (isRec) ImGui::PopStyleColor();
        };

        int globalCols = snap.config.enableGamepad ? 3 : 2;
        if (ImGui::BeginTable("##GlobalTable", globalCols, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn(u8"全局操作", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn(u8"键盘快捷键", ImGuiTableColumnFlags_WidthFixed, 134.0f * S);
            if (snap.config.enableGamepad) {
                ImGui::TableSetupColumn(u8"手柄组合键", ImGuiTableColumnFlags_WidthFixed, 150.0f * S);
            }
            ImGui::TableHeadersRow();

            auto addGlobalRow = [&](const char* rowName, const char* tid, const KeyCombo& kc, const GamepadCombo& pc) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(rowName);
                ImGui::TableNextColumn();
                renderKeyBtn(tid, tid, rowName, kc);
                if (snap.config.enableGamepad) {
                    ImGui::TableNextColumn();
                    std::string pid = std::string("pad_") + tid;
                    renderPadBtn(pid.c_str(), tid, rowName, pc);
                }
            };

            addGlobalRow(u8"呼出 / 隐藏本设置面板", "__panel__", snap.config.togglePanelKey, snap.config.padTogglePanel);
            addGlobalRow(u8"循环切换：上一个语言", "__prev__", snap.config.cyclePrevKey, snap.config.padCyclePrev);
            addGlobalRow(u8"循环切换：下一个语言", "__next__", snap.config.cycleNextKey, snap.config.padCycleNext);
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::TextUnformatted(u8"所有支持的语言（勾选加入循环 · 绑定直达键）");
        ImGui::SameLine(std::max(10.0f, ImGui::GetWindowContentRegionMax().x - 146.0f * S));
        if (ImGui::SmallButton(u8"全选循环")) EnqueueAction({ ActionKind::SelectAllCycle });
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"全不选")) EnqueueAction({ ActionKind::SelectNoneCycle });

        // Languages Scrollable Table
        float footerReserve = 74.0f * S;
        float listH = std::max(120.0f * S, ImGui::GetContentRegionAvail().y - footerReserve);
        if (ImGui::BeginChild("##LangList", ImVec2(0, listH), true)) {
            int cols = snap.config.enableGamepad ? 5 : 4;
            if (ImGui::BeginTable("##LangTable", cols, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn(u8"循环", ImGuiTableColumnFlags_WidthFixed, 42.0f * S);
                ImGui::TableSetupColumn(u8"语言", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn(u8"键盘直达", ImGuiTableColumnFlags_WidthFixed, 134.0f * S);
                if (snap.config.enableGamepad) {
                    ImGui::TableSetupColumn(u8"手柄直达", ImGuiTableColumnFlags_WidthFixed, 150.0f * S);
                }
                ImGui::TableSetupColumn(u8"操作", ImGuiTableColumnFlags_WidthFixed, 68.0f * S);
                ImGui::TableHeadersRow();

                for (size_t i = 0; i < snap.languages.size(); ++i) {
                    const auto& lang = snap.languages[i];
                    bool isCur = (lang.englishName == snap.currentLanguage);
                    std::string tid = "lang:" + lang.englishName;

                    ImGui::PushID(static_cast<int>(i));
                    ImGui::TableNextRow();

                    // Col 0: Cycle checkbox
                    ImGui::TableNextColumn();
                    bool inCycle = (snap.config.cycleLanguages.count(lang.englishName) > 0);
                    if (ImGui::Checkbox("##cyc", &inCycle)) {
                        PendingAction a;
                        a.kind = ActionKind::ToggleCycleLang;
                        a.strArg = lang.englishName;
                        a.boolArg = inCycle;
                        EnqueueAction(std::move(a));
                    }

                    // Col 1: Language name
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    std::string label = lang.displayName;
                    if (lang.displayName != lang.englishName) {
                        label += " (" + lang.englishName + ")";
                    }
                    if (isCur) {
                        ImGui::TextColored(kAmber, u8"● %s", label.c_str());
                    } else {
                        ImGui::TextUnformatted(label.c_str());
                    }

                    // Col 2: Keyboard hotkey
                    ImGui::TableNextColumn();
                    KeyCombo kc{};
                    auto kit = snap.config.languageHotkeys.find(lang.englishName);
                    if (kit != snap.config.languageHotkeys.end()) kc = kit->second;
                    renderKeyBtn("kb", tid, lang.displayName, kc);

                    // Col 3: Gamepad hotkey (optional)
                    if (snap.config.enableGamepad) {
                        ImGui::TableNextColumn();
                        GamepadCombo pc{};
                        auto pit = snap.config.languageGamepadHotkeys.find(lang.englishName);
                        if (pit != snap.config.languageGamepadHotkeys.end()) pc = pit->second;
                        renderPadBtn("gp", tid, lang.displayName, pc);
                    }

                    // Last Col: Switch Now
                    ImGui::TableNextColumn();
                    if (isCur) {
                        ImGui::BeginDisabled();
                        ImGui::Button(u8"使用中", ImVec2(60.0f * S, 26.0f * S));
                        ImGui::EndDisabled();
                    } else {
                        if (ImGui::Button(u8"切换", ImVec2(60.0f * S, 26.0f * S))) {
                            EnqueueAction({ ActionKind::SwitchLanguage, lang.englishName });
                        }
                    }

                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
        }
        ImGui::EndChild();

        ImGui::Spacing();

        // Bottom controls
        bool showToast = snap.config.showToast;
        if (ImGui::Checkbox(u8"右上角切换提示", &showToast)) {
            PendingAction a;
            a.kind = ActionKind::SetShowToast;
            a.boolArg = showToast;
            EnqueueAction(std::move(a));
        }
        ImGui::SameLine();
        bool enablePad = snap.config.enableGamepad;
        if (ImGui::Checkbox(u8"启用手柄快捷键", &enablePad)) {
            PendingAction a;
            a.kind = ActionKind::SetEnableGamepad;
            a.boolArg = enablePad;
            EnqueueAction(std::move(a));
        }

        ImGui::SameLine(std::max(10.0f, ImGui::GetWindowContentRegionMax().x - 236.0f * S));
        if (ImGui::Button(u8"配置目录", ImVec2(76.0f * S, 26.0f * S))) {
            EnqueueAction({ ActionKind::OpenConfigDir });
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"恢复默认", ImVec2(76.0f * S, 26.0f * S))) {
            EnqueueAction({ ActionKind::ResetDefaults });
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"关闭", ImVec2(64.0f * S, 26.0f * S))) {
            EnqueueAction({ ActionKind::HidePanel });
        }

        ImGui::TextColored(kMuted, u8"原版 L 键双语切换保持可用 · 配置自动保存至 %s",
                           ConfigManager::Instance().GetConfigFilePathUtf8().c_str());
    }
    ImGui::End();

    if (!open) {
        EnqueueAction({ ActionKind::HidePanel });
    }
}

HRESULT WINAPI HookedPresent(IDXGISwapChain* pSwapChain, UINT syncInterval, UINT flags) {
    if (!g_imguiInitialized) {
        if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_device))) && g_device) {
            g_device->GetImmediateContext(&g_context);

            DXGI_SWAP_CHAIN_DESC sd{};
            pSwapChain->GetDesc(&sd);
            g_gameHwnd = sd.OutputWindow;

            CreateRenderTarget(pSwapChain);

            IMGUI_CHECKVERSION();
            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;

            LoadUnicodeFonts(io);
            ApplyDiscoTheme(1.0f);

            ImGui_ImplWin32_Init(g_gameHwnd);
            ImGui_ImplDX11_Init(g_device, g_context);

            g_origWndProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrW(g_gameHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(HookedWndProc)));
            SetTimer(g_gameHwnd, kMainTimerId, 50, nullptr);

            g_imguiInitialized = true;
            LogInfo("DX11 Dear ImGui overlay & main-thread WndProc initialized.");
        }
    }

    if (g_imguiInitialized && g_context) {
        if (!g_mainRtv) {
            CreateRenderTarget(pSwapChain);
        }

        UiSnapshot snap;
        {
            std::lock_guard<std::mutex> lock(g_uiMutex);
            snap = g_ui;
        }

        if (g_mainRtv && (snap.panelVisible || snap.toastActive)) {
            ImGuiIO& io = ImGui::GetIO();
            io.MouseDrawCursor = snap.panelVisible;

            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();

            float effectiveScale = ComputeEffectiveScale(snap.config.uiScale, g_gameHwnd, io.DisplaySize);
            if (std::fabs(effectiveScale - g_appliedScale) > 0.01f) {
                ApplyDiscoTheme(effectiveScale);
            }

            ImGui::NewFrame();

            RenderToast(snap, effectiveScale);
            RenderSettingsPanel(snap, effectiveScale);

            ImGui::Render();
            g_context->OMSetRenderTargets(1, &g_mainRtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        }
    }

    return g_origPresent(pSwapChain, syncInterval, flags);
}

HRESULT WINAPI HookedResizeBuffers(IDXGISwapChain* pSwapChain, UINT bufferCount, UINT width, UINT height,
                                   DXGI_FORMAT newFormat, UINT swapChainFlags) {
    CleanupRenderTarget();
    return g_origResizeBuffers(pSwapChain, bufferCount, width, height, newFormat, swapChainFlags);
}

bool InstallDX11Hooks() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"DiscoMultiLangDummyDX11";
    RegisterClassExW(&wc);

    HWND dummyHwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW,
                                     0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
    if (!dummyHwnd) {
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return false;
    }

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = dummyHwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    IDXGISwapChain* dummySwap = nullptr;
    ID3D11Device* dummyDev = nullptr;
    ID3D11DeviceContext* dummyCtx = nullptr;
    D3D_FEATURE_LEVEL featureLevel{};

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
        &sd, &dummySwap, &dummyDev, &featureLevel, &dummyCtx);
    if (FAILED(hr)) {
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
            &sd, &dummySwap, &dummyDev, &featureLevel, &dummyCtx);
    }

    void* presentAddr = nullptr;
    void* resizeAddr = nullptr;
    if (SUCCEEDED(hr) && dummySwap) {
        void** vtable = *reinterpret_cast<void***>(dummySwap);
        presentAddr = vtable[8];
        resizeAddr = vtable[13];
    }

    if (dummySwap) dummySwap->Release();
    if (dummyCtx)  dummyCtx->Release();
    if (dummyDev)  dummyDev->Release();
    DestroyWindow(dummyHwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    if (!presentAddr || !resizeAddr) {
        LogError("Failed to obtain DX11 SwapChain vtable addresses.");
        return false;
    }

    if (MH_Initialize() != MH_OK) {
        LogError("MH_Initialize failed.");
        return false;
    }
    if (MH_CreateHook(presentAddr, reinterpret_cast<void*>(&HookedPresent),
                      reinterpret_cast<void**>(&g_origPresent)) != MH_OK) {
        LogError("MH_CreateHook(Present) failed.");
        return false;
    }
    if (MH_CreateHook(resizeAddr, reinterpret_cast<void*>(&HookedResizeBuffers),
                      reinterpret_cast<void**>(&g_origResizeBuffers)) != MH_OK) {
        LogError("MH_CreateHook(ResizeBuffers) failed.");
        return false;
    }
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
        LogError("MH_EnableHook failed.");
        return false;
    }

    g_hooksInstalled = true;
    LogInfo("Installed DX11 Present & ResizeBuffers hooks.");
    return true;
}

DWORD WINAPI BootstrapThread(LPVOID) {
    LogInfo("DiscoMultiLang Windows/Proton bootstrap thread started.");
    // Wait briefly until d3d11.dll & GameAssembly.dll are loaded by UnityPlayer
    for (int tries = 0; tries < 240 && g_running; ++tries) {
        if (GetModuleHandleW(L"d3d11.dll") && GetModuleHandleW(L"GameAssembly.dll")) {
            break;
        }
        Sleep(250);
    }
    if (!g_running) return 0;

    if (!InstallDX11Hooks()) {
        LogError("Could not initialize DX11 overlay hooks.");
    }
    return 0;
}

} // namespace

void StartOverlaySystem() {
    if (g_running.exchange(true)) return;
    HANDLE th = CreateThread(nullptr, 0, BootstrapThread, nullptr, 0, nullptr);
    if (th) CloseHandle(th);
}

void StopOverlaySystem() {
    if (!g_running.exchange(false)) return;
    if (g_gameHwnd) {
        KillTimer(g_gameHwnd, kMainTimerId);
        if (g_origWndProc) {
            SetWindowLongPtrW(g_gameHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_origWndProc));
        }
    }
    if (g_hooksInstalled) {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
    }
    CleanupRenderTarget();
}

} // namespace disco
