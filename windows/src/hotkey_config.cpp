#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <fstream>
#include <nlohmann/json.hpp>

#include "hotkey_config.h"

namespace disco {

using nlohmann::json;

uint32_t GetCurrentWinModifiers() {
    uint32_t mods = kModNone;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000)   mods |= kModShift;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) mods |= kModControl;
    if (GetAsyncKeyState(VK_MENU) & 0x8000)    mods |= kModAlt;
    return mods;
}

bool IsModifierOnlyVK(int32_t vk) {
    switch (vk) {
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_MENU: case VK_LMENU: case VK_RMENU:
        case VK_LWIN: case VK_RWIN:
        case VK_CAPITAL:
            return true;
        default:
            return false;
    }
}

bool IsFunctionVK(int32_t vk) {
    return vk >= VK_F1 && vk <= VK_F24;
}

static std::string VirtualKeyName(int32_t vk) {
    if (vk >= 'A' && vk <= 'Z') {
        return std::string(1, static_cast<char>(vk));
    }
    if (vk >= '0' && vk <= '9') {
        return std::string(1, static_cast<char>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return "F" + std::to_string(vk - VK_F1 + 1);
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        return "Num" + std::to_string(vk - VK_NUMPAD0);
    }

    switch (vk) {
        case VK_OEM_3:      return "`";
        case VK_OEM_MINUS:  return "-";
        case VK_OEM_PLUS:   return "=";
        case VK_OEM_4:      return "[";
        case VK_OEM_6:      return "]";
        case VK_OEM_5:      return "\\";
        case VK_OEM_1:      return ";";
        case VK_OEM_7:      return "'";
        case VK_OEM_COMMA:  return ",";
        case VK_OEM_PERIOD: return ".";
        case VK_OEM_2:      return "/";

        case VK_SPACE:      return "Space";
        case VK_TAB:        return "Tab";
        case VK_RETURN:     return "Enter";
        case VK_LEFT:       return "Left";
        case VK_RIGHT:      return "Right";
        case VK_UP:         return "Up";
        case VK_DOWN:       return "Down";
        case VK_HOME:       return "Home";
        case VK_END:        return "End";
        case VK_PRIOR:      return "PgUp";
        case VK_NEXT:       return "PgDn";
        case VK_INSERT:     return "Ins";
        case VK_MULTIPLY:   return "Num*";
        case VK_ADD:        return "Num+";
        case VK_SUBTRACT:   return "Num-";
        case VK_DECIMAL:    return "Num.";
        case VK_DIVIDE:     return "Num/";
        default:
            return "VK(" + std::to_string(vk) + ")";
    }
}

std::string KeyComboToString(const KeyCombo& combo) {
    if (!combo.IsBound()) return u8"未绑定";
    std::string out;
    if (combo.modifiers & kModControl) out += "Ctrl+";
    if (combo.modifiers & kModAlt)     out += "Alt+";
    if (combo.modifiers & kModShift)   out += "Shift+";
    out += VirtualKeyName(combo.vk);
    return out;
}

std::string GamepadComboToString(const GamepadCombo& combo) {
    if (!combo.IsBound()) return u8"未绑定";
    std::vector<const char*> parts;
    uint32_t b = combo.buttons;
    if (b & kPadLB)        parts.push_back("LB");
    if (b & kPadRB)        parts.push_back("RB");
    if (b & kPadLT)        parts.push_back("LT");
    if (b & kPadRT)        parts.push_back("RT");
    if (b & kPadBack)      parts.push_back("View");
    if (b & kPadStart)     parts.push_back("Menu");
    if (b & kPadL3)        parts.push_back("L3");
    if (b & kPadR3)        parts.push_back("R3");
    if (b & kPadDpadUp)    parts.push_back("D-Up");
    if (b & kPadDpadDown)  parts.push_back("D-Down");
    if (b & kPadDpadLeft)  parts.push_back("D-Left");
    if (b & kPadDpadRight) parts.push_back("D-Right");
    if (b & kPadA)         parts.push_back("A");
    if (b & kPadB)         parts.push_back("B");
    if (b & kPadX)         parts.push_back("X");
    if (b & kPadY)         parts.push_back("Y");

    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) out += "+";
        out += parts[i];
    }
    return out.empty() ? u8"未绑定" : out;
}

static json KeyComboToJson(const KeyCombo& c) {
    return json{
        {"vk", c.vk},
        {"modifiers", c.modifiers},
        {"label", KeyComboToString(c)}
    };
}

static KeyCombo JsonToKeyCombo(const json& j, KeyCombo fallback) {
    if (!j.is_object() || !j.contains("vk") || !j["vk"].is_number_integer()) return fallback;
    KeyCombo c;
    c.vk = j["vk"].get<int32_t>();
    c.modifiers = j.value("modifiers", 0u);
    return c;
}

static json GamepadComboToJson(const GamepadCombo& c) {
    return json{
        {"buttons", c.buttons},
        {"label", GamepadComboToString(c)}
    };
}

static GamepadCombo JsonToGamepadCombo(const json& j, GamepadCombo fallback) {
    if (!j.is_object() || !j.contains("buttons") || !j["buttons"].is_number_unsigned()) return fallback;
    return GamepadCombo{ j["buttons"].get<uint32_t>() };
}

static std::string DisplayForLang(const std::string& eng, const std::vector<LanguageInfo>& list) {
    for (const auto& l : list) {
        if (l.englishName == eng) return l.displayName;
    }
    return eng;
}

ConfigManager& ConfigManager::Instance() {
    static ConfigManager inst;
    return inst;
}

std::wstring ConfigManager::GetConfigFilePathWide() const {
    return GetSupportDirPathWide() + L"\\config.json";
}

std::string ConfigManager::GetConfigFilePathUtf8() const {
    return GetSupportDirPathUtf8() + "\\config.json";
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

    std::ifstream ifs(GetConfigFilePathWide());
    if (!ifs.is_open()) {
        LogInfo("No existing config.json, creating defaults.");
        Save();
        return;
    }

    try {
        json root;
        ifs >> root;
        if (!root.is_object()) return;

        if (root.contains("togglePanelKey"))
            config_.togglePanelKey = JsonToKeyCombo(root["togglePanelKey"], config_.togglePanelKey);
        if (root.contains("cyclePrevKey"))
            config_.cyclePrevKey = JsonToKeyCombo(root["cyclePrevKey"], config_.cyclePrevKey);
        if (root.contains("cycleNextKey"))
            config_.cycleNextKey = JsonToKeyCombo(root["cycleNextKey"], config_.cycleNextKey);

        config_.enableGamepad = root.value("enableGamepad", config_.enableGamepad);
        if (root.contains("padTogglePanel"))
            config_.padTogglePanel = JsonToGamepadCombo(root["padTogglePanel"], config_.padTogglePanel);
        if (root.contains("padCyclePrev"))
            config_.padCyclePrev = JsonToGamepadCombo(root["padCyclePrev"], config_.padCyclePrev);
        if (root.contains("padCycleNext"))
            config_.padCycleNext = JsonToGamepadCombo(root["padCycleNext"], config_.padCycleNext);

        config_.showToast = root.value("showToast", config_.showToast);
        config_.uiScale = root.value("uiScale", config_.uiScale);
        if (config_.uiScale < 0.0f || config_.uiScale > 3.0f) {
            config_.uiScale = 0.0f;
        }

        if (root.contains("languageHotkeys") && root["languageHotkeys"].is_object()) {
            for (auto& [k, v] : root["languageHotkeys"].items()) {
                KeyCombo c = JsonToKeyCombo(v, KeyCombo{});
                if (c.IsBound()) config_.languageHotkeys[k] = c;
            }
        }
        if (root.contains("languageGamepadHotkeys") && root["languageGamepadHotkeys"].is_object()) {
            for (auto& [k, v] : root["languageGamepadHotkeys"].items()) {
                GamepadCombo c = JsonToGamepadCombo(v, GamepadCombo{});
                if (c.IsBound()) config_.languageGamepadHotkeys[k] = c;
            }
        }
        if (root.contains("cycleLanguages") && root["cycleLanguages"].is_array()) {
            config_.cycleLanguages.clear();
            for (const auto& item : root["cycleLanguages"]) {
                if (item.is_string()) config_.cycleLanguages.insert(item.get<std::string>());
            }
        }

        if (!config_.togglePanelKey.IsBound()) {
            config_.togglePanelKey = KeyCombo{ VK_F9, kModNone };
        }
        LogInfo("Loaded config from " + GetConfigFilePathUtf8());
    } catch (const std::exception& e) {
        LogError(std::string("Failed to parse config.json: ") + e.what());
    }
}

void ConfigManager::Save() const {
    try {
        json langKeys = json::object();
        for (const auto& kv : config_.languageHotkeys) {
            if (kv.second.IsBound()) langKeys[kv.first] = KeyComboToJson(kv.second);
        }

        json langPads = json::object();
        for (const auto& kv : config_.languageGamepadHotkeys) {
            if (kv.second.IsBound()) langPads[kv.first] = GamepadComboToJson(kv.second);
        }

        json cycleArr = json::array();
        for (const auto& lang : config_.cycleLanguages) {
            cycleArr.push_back(lang);
        }

        json root = {
            {"togglePanelKey", KeyComboToJson(config_.togglePanelKey)},
            {"cyclePrevKey", KeyComboToJson(config_.cyclePrevKey)},
            {"cycleNextKey", KeyComboToJson(config_.cycleNextKey)},
            {"enableGamepad", config_.enableGamepad},
            {"padTogglePanel", GamepadComboToJson(config_.padTogglePanel)},
            {"padCyclePrev", GamepadComboToJson(config_.padCyclePrev)},
            {"padCycleNext", GamepadComboToJson(config_.padCycleNext)},
            {"showToast", config_.showToast},
            {"uiScale", config_.uiScale},
            {"languageHotkeys", langKeys},
            {"languageGamepadHotkeys", langPads},
            {"cycleLanguages", cycleArr}
        };

        std::ofstream ofs(GetConfigFilePathWide(), std::ios::binary | std::ios::trunc);
        if (ofs.is_open()) {
            ofs << root.dump(2) << "\n";
        }
    } catch (const std::exception& e) {
        LogError(std::string("Failed to save config.json: ") + e.what());
    }
}

std::string ConfigManager::ClearKeyConflicts(const KeyCombo& combo, const std::string& excludeTarget,
                                             const std::vector<LanguageInfo>& supportedLanguages) {
    if (!combo.IsBound()) return "";
    std::string cleared;

    if (excludeTarget != "__panel__" && config_.togglePanelKey == combo) {
        config_.togglePanelKey = KeyCombo{ VK_F9, kModNone };
        cleared = u8"呼出设置面板（已重置为 F9）";
    }
    if (excludeTarget != "__prev__" && config_.cyclePrevKey == combo) {
        config_.cyclePrevKey = KeyCombo{};
        cleared = u8"上一个语言";
    }
    if (excludeTarget != "__next__" && config_.cycleNextKey == combo) {
        config_.cycleNextKey = KeyCombo{};
        cleared = u8"下一个语言";
    }
    for (auto it = config_.languageHotkeys.begin(); it != config_.languageHotkeys.end(); ) {
        if ("lang:" + it->first != excludeTarget && it->second == combo) {
            cleared = DisplayForLang(it->first, supportedLanguages);
            it = config_.languageHotkeys.erase(it);
        } else {
            ++it;
        }
    }
    return cleared;
}

std::string ConfigManager::ClearGamepadConflicts(const GamepadCombo& combo, const std::string& excludeTarget,
                                                 const std::vector<LanguageInfo>& supportedLanguages) {
    if (!combo.IsBound()) return "";
    std::string cleared;

    if (excludeTarget != "__panel__" && config_.padTogglePanel == combo) {
        config_.padTogglePanel = GamepadCombo{};
        cleared = u8"呼出设置面板";
    }
    if (excludeTarget != "__prev__" && config_.padCyclePrev == combo) {
        config_.padCyclePrev = GamepadCombo{};
        cleared = u8"上一个语言";
    }
    if (excludeTarget != "__next__" && config_.padCycleNext == combo) {
        config_.padCycleNext = GamepadCombo{};
        cleared = u8"下一个语言";
    }
    for (auto it = config_.languageGamepadHotkeys.begin(); it != config_.languageGamepadHotkeys.end(); ) {
        if ("lang:" + it->first != excludeTarget && it->second == combo) {
            cleared = DisplayForLang(it->first, supportedLanguages);
            it = config_.languageGamepadHotkeys.erase(it);
        } else {
            ++it;
        }
    }
    return cleared;
}

std::string ConfigManager::SetKeyBinding(const std::string& targetId, const KeyCombo& combo,
                                         const std::vector<LanguageInfo>& supportedLanguages) {
    std::string conflict = ClearKeyConflicts(combo, targetId, supportedLanguages);
    if (targetId == "__panel__") {
        config_.togglePanelKey = combo.IsBound() ? combo : KeyCombo{ VK_F9, kModNone };
    } else if (targetId == "__prev__") {
        config_.cyclePrevKey = combo;
    } else if (targetId == "__next__") {
        config_.cycleNextKey = combo;
    } else if (targetId.rfind("lang:", 0) == 0) {
        std::string eng = targetId.substr(5);
        if (combo.IsBound()) config_.languageHotkeys[eng] = combo;
        else config_.languageHotkeys.erase(eng);
    }
    Save();
    return conflict;
}

std::string ConfigManager::SetGamepadBinding(const std::string& targetId, const GamepadCombo& combo,
                                             const std::vector<LanguageInfo>& supportedLanguages) {
    std::string conflict = ClearGamepadConflicts(combo, targetId, supportedLanguages);
    if (targetId == "__panel__") {
        config_.padTogglePanel = combo;
    } else if (targetId == "__prev__") {
        config_.padCyclePrev = combo;
    } else if (targetId == "__next__") {
        config_.padCycleNext = combo;
    } else if (targetId.rfind("lang:", 0) == 0) {
        std::string eng = targetId.substr(5);
        if (combo.IsBound()) config_.languageGamepadHotkeys[eng] = combo;
        else config_.languageGamepadHotkeys.erase(eng);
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
