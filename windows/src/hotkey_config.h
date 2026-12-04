#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "disco_bridge.h"

namespace disco {

enum ModifierMask : uint32_t {
    kModNone    = 0,
    kModShift   = 1 << 0,
    kModControl = 1 << 1,
    kModAlt     = 1 << 2,
};

// Matches XINPUT_GAMEPAD_* bits (0..15) + virtual trigger bits (16..17)
enum GamepadButtonMask : uint32_t {
    kPadNone      = 0,
    kPadDpadUp    = 0x0001,
    kPadDpadDown  = 0x0002,
    kPadDpadLeft  = 0x0004,
    kPadDpadRight = 0x0008,
    kPadStart     = 0x0010,
    kPadBack      = 0x0020, // View / Select
    kPadL3        = 0x0040,
    kPadR3        = 0x0080,
    kPadLB        = 0x0100,
    kPadRB        = 0x0200,
    kPadA         = 0x1000,
    kPadB         = 0x2000,
    kPadX         = 0x4000,
    kPadY         = 0x8000,
    kPadLT        = 0x10000,
    kPadRT        = 0x20000,
};

struct KeyCombo {
    int32_t vk = -1;          // Win32 Virtual-Key code (VK_*), -1 means unbound
    uint32_t modifiers = 0;   // ModifierMask bitmask

    bool IsBound() const { return vk > 0; }
    bool operator==(const KeyCombo& other) const {
        return vk == other.vk && modifiers == other.modifiers;
    }
    bool operator!=(const KeyCombo& other) const { return !(*this == other); }
};

struct GamepadCombo {
    uint32_t buttons = 0;     // GamepadButtonMask bitmask, 0 means unbound

    bool IsBound() const { return buttons != 0; }
    bool operator==(const GamepadCombo& other) const { return buttons == other.buttons; }
    bool operator!=(const GamepadCombo& other) const { return buttons != other.buttons; }
};

struct PluginConfig {
    // Keyboard defaults: F9 panel, Alt+[ prev, Alt+] next
    KeyCombo togglePanelKey{ 0x78 /* VK_F9 */, kModNone };
    KeyCombo cyclePrevKey{ 0xDB /* VK_OEM_4 '[' */, kModAlt };
    KeyCombo cycleNextKey{ 0xDD /* VK_OEM_6 ']' */, kModAlt };

    // Gamepad defaults (Steam Deck / Xbox / PlayStation via Steam Input XInput):
    bool enableGamepad = true;
    GamepadCombo padTogglePanel{ kPadLB | kPadRB | kPadBack };
    GamepadCombo padCyclePrev{ kPadLB | kPadRB | kPadDpadLeft };
    GamepadCombo padCycleNext{ kPadLB | kPadRB | kPadDpadRight };

    bool showToast = true;
    float uiScale = 0.0f;     // 0.0f = Auto (DPI + resolution aware), else 1.0f..2.5f

    std::map<std::string, KeyCombo> languageHotkeys;
    std::map<std::string, GamepadCombo> languageGamepadHotkeys;
    std::set<std::string> cycleLanguages;
};

uint32_t GetCurrentWinModifiers();
bool IsModifierOnlyVK(int32_t vk);
bool IsFunctionVK(int32_t vk);
std::string KeyComboToString(const KeyCombo& combo);
std::string GamepadComboToString(const GamepadCombo& combo);

class ConfigManager {
public:
    static ConfigManager& Instance();

    std::wstring GetConfigFilePathWide() const;
    std::string GetConfigFilePathUtf8() const;

    void Load(const std::vector<LanguageInfo>& supportedLanguages);
    void Save() const;
    void ResetDefaults(const std::vector<LanguageInfo>& supportedLanguages);

    PluginConfig& Config() { return config_; }
    const PluginConfig& Config() const { return config_; }

    // Target IDs: "__panel__", "__prev__", "__next__", or "lang:<englishName>"
    std::string SetKeyBinding(const std::string& targetId, const KeyCombo& combo,
                              const std::vector<LanguageInfo>& supportedLanguages);
    std::string SetGamepadBinding(const std::string& targetId, const GamepadCombo& combo,
                                  const std::vector<LanguageInfo>& supportedLanguages);

    std::vector<std::string> GetActiveCycleOrder(const std::vector<LanguageInfo>& supportedLanguages) const;

private:
    ConfigManager() = default;
    std::string ClearKeyConflicts(const KeyCombo& combo, const std::string& excludeTarget,
                                  const std::vector<LanguageInfo>& supportedLanguages);
    std::string ClearGamepadConflicts(const GamepadCombo& combo, const std::string& excludeTarget,
                                      const std::vector<LanguageInfo>& supportedLanguages);

    PluginConfig config_;
};

} // namespace disco
