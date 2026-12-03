#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include "hotkey_config.h"

namespace disco {

uint32_t NormalizeNSModifiers(uint64_t flags) {
    uint32_t mask = kModNone;
    if (flags & NSEventModifierFlagShift)   mask |= kModShift;
    if (flags & NSEventModifierFlagControl) mask |= kModControl;
    if (flags & NSEventModifierFlagOption)  mask |= kModOption;
    if (flags & NSEventModifierFlagCommand) mask |= kModCommand;
    return mask;
}

bool IsModifierOnlyKeyCode(int32_t keyCode) {
    switch (keyCode) {
        case kVK_Command:
        case kVK_RightCommand:
        case kVK_Shift:
        case kVK_RightShift:
        case kVK_CapsLock:
        case kVK_Option:
        case kVK_RightOption:
        case kVK_Control:
        case kVK_RightControl:
        case kVK_Function:
            return true;
        default:
            return false;
    }
}

bool IsFunctionKeyCode(int32_t keyCode) {
    switch (keyCode) {
        case kVK_F1: case kVK_F2: case kVK_F3: case kVK_F4:
        case kVK_F5: case kVK_F6: case kVK_F7: case kVK_F8:
        case kVK_F9: case kVK_F10: case kVK_F11: case kVK_F12:
        case kVK_F13: case kVK_F14: case kVK_F15: case kVK_F16:
        case kVK_F17: case kVK_F18: case kVK_F19: case kVK_F20:
            return true;
        default:
            return false;
    }
}

static std::string KeyCodeName(int32_t keyCode) {
    switch (keyCode) {
        case kVK_ANSI_A: return "A";
        case kVK_ANSI_B: return "B";
        case kVK_ANSI_C: return "C";
        case kVK_ANSI_D: return "D";
        case kVK_ANSI_E: return "E";
        case kVK_ANSI_F: return "F";
        case kVK_ANSI_G: return "G";
        case kVK_ANSI_H: return "H";
        case kVK_ANSI_I: return "I";
        case kVK_ANSI_J: return "J";
        case kVK_ANSI_K: return "K";
        case kVK_ANSI_L: return "L";
        case kVK_ANSI_M: return "M";
        case kVK_ANSI_N: return "N";
        case kVK_ANSI_O: return "O";
        case kVK_ANSI_P: return "P";
        case kVK_ANSI_Q: return "Q";
        case kVK_ANSI_R: return "R";
        case kVK_ANSI_S: return "S";
        case kVK_ANSI_T: return "T";
        case kVK_ANSI_U: return "U";
        case kVK_ANSI_V: return "V";
        case kVK_ANSI_W: return "W";
        case kVK_ANSI_X: return "X";
        case kVK_ANSI_Y: return "Y";
        case kVK_ANSI_Z: return "Z";

        case kVK_ANSI_0: return "0";
        case kVK_ANSI_1: return "1";
        case kVK_ANSI_2: return "2";
        case kVK_ANSI_3: return "3";
        case kVK_ANSI_4: return "4";
        case kVK_ANSI_5: return "5";
        case kVK_ANSI_6: return "6";
        case kVK_ANSI_7: return "7";
        case kVK_ANSI_8: return "8";
        case kVK_ANSI_9: return "9";

        case kVK_F1:  return "F1";
        case kVK_F2:  return "F2";
        case kVK_F3:  return "F3";
        case kVK_F4:  return "F4";
        case kVK_F5:  return "F5";
        case kVK_F6:  return "F6";
        case kVK_F7:  return "F7";
        case kVK_F8:  return "F8";
        case kVK_F9:  return "F9";
        case kVK_F10: return "F10";
        case kVK_F11: return "F11";
        case kVK_F12: return "F12";
        case kVK_F13: return "F13";
        case kVK_F14: return "F14";
        case kVK_F15: return "F15";
        case kVK_F16: return "F16";
        case kVK_F17: return "F17";
        case kVK_F18: return "F18";
        case kVK_F19: return "F19";
        case kVK_F20: return "F20";

        case kVK_ANSI_Grave:        return "`";
        case kVK_ANSI_Minus:        return "-";
        case kVK_ANSI_Equal:        return "=";
        case kVK_ANSI_LeftBracket:  return "[";
        case kVK_ANSI_RightBracket: return "]";
        case kVK_ANSI_Backslash:    return "\\";
        case kVK_ANSI_Semicolon:    return ";";
        case kVK_ANSI_Quote:        return "'";
        case kVK_ANSI_Comma:        return ",";
        case kVK_ANSI_Period:       return ".";
        case kVK_ANSI_Slash:        return "/";

        case kVK_Space:         return "Space";
        case kVK_Tab:           return "Tab";
        case kVK_Return:        return "Return";
        case kVK_LeftArrow:     return "←";
        case kVK_RightArrow:    return "→";
        case kVK_UpArrow:       return "↑";
        case kVK_DownArrow:     return "↓";
        case kVK_Home:          return "Home";
        case kVK_End:           return "End";
        case kVK_PageUp:        return "PgUp";
        case kVK_PageDown:      return "PgDn";

        case kVK_ANSI_Keypad0:        return "Num0";
        case kVK_ANSI_Keypad1:        return "Num1";
        case kVK_ANSI_Keypad2:        return "Num2";
        case kVK_ANSI_Keypad3:        return "Num3";
        case kVK_ANSI_Keypad4:        return "Num4";
        case kVK_ANSI_Keypad5:        return "Num5";
        case kVK_ANSI_Keypad6:        return "Num6";
        case kVK_ANSI_Keypad7:        return "Num7";
        case kVK_ANSI_Keypad8:        return "Num8";
        case kVK_ANSI_Keypad9:        return "Num9";
        case kVK_ANSI_KeypadDecimal:  return "Num.";
        case kVK_ANSI_KeypadMultiply: return "Num*";
        case kVK_ANSI_KeypadPlus:     return "Num+";
        case kVK_ANSI_KeypadDivide:   return "Num/";
        case kVK_ANSI_KeypadMinus:    return "Num-";
        case kVK_ANSI_KeypadEnter:    return "NumEnter";
        case kVK_ANSI_KeypadEquals:   return "Num=";
        default:
            return "Key(" + std::to_string(keyCode) + ")";
    }
}

std::string KeyComboToString(const KeyCombo& combo) {
    if (!combo.IsBound()) return "未绑定";
    std::string out;
    if (combo.modifiers & kModControl) out += "⌃";
    if (combo.modifiers & kModOption)  out += "⌥";
    if (combo.modifiers & kModShift)   out += "⇧";
    if (combo.modifiers & kModCommand) out += "⌘";
    out += KeyCodeName(combo.keyCode);
    return out;
}

static NSDictionary* KeyComboToDict(const KeyCombo& combo) {
    return @{
        @"keyCode": @(combo.keyCode),
        @"modifiers": @(combo.modifiers),
        @"label": [NSString stringWithUTF8String:KeyComboToString(combo).c_str()] ?: @""
    };
}

static KeyCombo DictToKeyCombo(id obj, KeyCombo fallback) {
    if (![obj isKindOfClass:[NSDictionary class]]) return fallback;
    NSDictionary* dict = (NSDictionary*)obj;
    NSNumber* kc = dict[@"keyCode"];
    NSNumber* mod = dict[@"modifiers"];
    if (![kc isKindOfClass:[NSNumber class]]) return fallback;
    KeyCombo res;
    res.keyCode = [kc intValue];
    res.modifiers = [mod isKindOfClass:[NSNumber class]] ? [mod unsignedIntValue] : 0;
    return res;
}

ConfigManager& ConfigManager::Instance() {
    static ConfigManager inst;
    return inst;
}

std::string ConfigManager::GetConfigFilePath() const {
    return GetSupportDirPath() + "/config.json";
}

void ConfigManager::ResetDefaults(const std::vector<LanguageInfo>& supportedLanguages) {
    config_ = PluginConfig{};
    config_.cycleLanguages.clear();
    for (const auto& lang : supportedLanguages) {
        config_.cycleLanguages.insert(lang.englishName);
    }
    Save();
}

void ConfigManager::Load(const std::vector<LanguageInfo>& supportedLanguages) {
    config_ = PluginConfig{};
    for (const auto& lang : supportedLanguages) {
        config_.cycleLanguages.insert(lang.englishName);
    }

    @autoreleasepool {
        NSString* path = [NSString stringWithUTF8String:GetConfigFilePath().c_str()];
        NSData* data = [NSData dataWithContentsOfFile:path];
        if (!data) {
            LogInfo("No existing config.json, creating default config.");
            Save();
            return;
        }

        NSError* err = nil;
        id root = [NSJSONSerialization JSONObjectWithData:data options:0 error:&err];
        if (err || ![root isKindOfClass:[NSDictionary class]]) {
            LogError("Failed to parse config.json; keeping defaults.");
            return;
        }

        NSDictionary* dict = (NSDictionary*)root;
        config_.togglePanelKey = DictToKeyCombo(dict[@"togglePanelKey"], config_.togglePanelKey);
        config_.cyclePrevKey   = DictToKeyCombo(dict[@"cyclePrevKey"], config_.cyclePrevKey);
        config_.cycleNextKey   = DictToKeyCombo(dict[@"cycleNextKey"], config_.cycleNextKey);

        if ([dict[@"showToast"] isKindOfClass:[NSNumber class]]) {
            config_.showToast = [dict[@"showToast"] boolValue];
        }

        if ([dict[@"languageHotkeys"] isKindOfClass:[NSDictionary class]]) {
            NSDictionary* map = dict[@"languageHotkeys"];
            for (NSString* key in map) {
                KeyCombo combo = DictToKeyCombo(map[key], KeyCombo{});
                if (combo.IsBound()) {
                    config_.languageHotkeys[[key UTF8String]] = combo;
                }
            }
        }

        if ([dict[@"cycleLanguages"] isKindOfClass:[NSArray class]]) {
            config_.cycleLanguages.clear();
            for (id item in (NSArray*)dict[@"cycleLanguages"]) {
                if ([item isKindOfClass:[NSString class]]) {
                    config_.cycleLanguages.insert([(NSString*)item UTF8String]);
                }
            }
        }

        // Ensure togglePanelKey is always usable if somehow corrupted
        if (!config_.togglePanelKey.IsBound()) {
            config_.togglePanelKey = KeyCombo{ kVK_F9, kModNone };
        }
        LogInfo("Loaded config from " + GetConfigFilePath());
    }
}

void ConfigManager::Save() const {
    @autoreleasepool {
        NSMutableDictionary* langMap = [NSMutableDictionary dictionary];
        for (const auto& kv : config_.languageHotkeys) {
            if (kv.second.IsBound()) {
                NSString* key = [NSString stringWithUTF8String:kv.first.c_str()];
                if (key) {
                    langMap[key] = KeyComboToDict(kv.second);
                }
            }
        }

        NSMutableArray* cycleArr = [NSMutableArray array];
        for (const auto& lang : config_.cycleLanguages) {
            NSString* s = [NSString stringWithUTF8String:lang.c_str()];
            if (s) [cycleArr addObject:s];
        }

        NSDictionary* root = @{
            @"togglePanelKey": KeyComboToDict(config_.togglePanelKey),
            @"cyclePrevKey": KeyComboToDict(config_.cyclePrevKey),
            @"cycleNextKey": KeyComboToDict(config_.cycleNextKey),
            @"showToast": @(config_.showToast),
            @"languageHotkeys": langMap,
            @"cycleLanguages": cycleArr,
        };

        NSError* err = nil;
        NSData* json = [NSJSONSerialization dataWithJSONObject:root
                                                       options:NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys
                                                         error:&err];
        if (err || !json) {
            LogError("Failed to serialize config.json");
            return;
        }
        NSString* path = [NSString stringWithUTF8String:GetConfigFilePath().c_str()];
        [json writeToFile:path atomically:YES];
    }
}

static std::string DisplayForLang(const std::string& eng, const std::vector<LanguageInfo>& list) {
    for (const auto& l : list) {
        if (l.englishName == eng) return l.displayName;
    }
    return eng;
}

std::string ConfigManager::ClearConflictsFor(const KeyCombo& combo, const std::string& excludeTarget,
                                             const std::vector<LanguageInfo>& supportedLanguages) {
    if (!combo.IsBound()) return "";
    std::string clearedLabel;

    if (excludeTarget != "__panel__" && config_.togglePanelKey == combo) {
        // Don't allow stealing panel key completely without warning; clear only if another key isn't panel
        config_.togglePanelKey = KeyCombo{ kVK_F9, kModNone };
        clearedLabel = "呼出设置面板（已重置为 F9）";
    }
    if (excludeTarget != "__prev__" && config_.cyclePrevKey == combo) {
        config_.cyclePrevKey = KeyCombo{};
        clearedLabel = "上一个语言";
    }
    if (excludeTarget != "__next__" && config_.cycleNextKey == combo) {
        config_.cycleNextKey = KeyCombo{};
        clearedLabel = "下一个语言";
    }
    for (auto it = config_.languageHotkeys.begin(); it != config_.languageHotkeys.end(); ) {
        std::string tid = "lang:" + it->first;
        if (tid != excludeTarget && it->second == combo) {
            clearedLabel = DisplayForLang(it->first, supportedLanguages);
            it = config_.languageHotkeys.erase(it);
        } else {
            ++it;
        }
    }
    return clearedLabel;
}

std::string ConfigManager::SetBinding(const std::string& targetId, const KeyCombo& combo,
                                      const std::vector<LanguageInfo>& supportedLanguages) {
    std::string conflict = ClearConflictsFor(combo, targetId, supportedLanguages);

    if (targetId == "__panel__") {
        config_.togglePanelKey = combo.IsBound() ? combo : KeyCombo{ kVK_F9, kModNone };
    } else if (targetId == "__prev__") {
        config_.cyclePrevKey = combo;
    } else if (targetId == "__next__") {
        config_.cycleNextKey = combo;
    } else if (targetId.rfind("lang:", 0) == 0) {
        std::string eng = targetId.substr(5);
        if (combo.IsBound()) {
            config_.languageHotkeys[eng] = combo;
        } else {
            config_.languageHotkeys.erase(eng);
        }
    }

    Save();
    return conflict;
}

std::vector<std::string> ConfigManager::GetActiveCycleOrder(const std::vector<LanguageInfo>& supportedLanguages) const {
    std::vector<std::string> out;
    for (const auto& lang : supportedLanguages) {
        if (config_.cycleLanguages.count(lang.englishName)) {
            out.push_back(lang.englishName);
        }
    }
    return out;
}

} // namespace disco
