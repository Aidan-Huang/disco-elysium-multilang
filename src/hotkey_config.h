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
    kModOption  = 1 << 2,
    kModCommand = 1 << 3,
};

struct KeyCombo {
    int32_t keyCode = -1;      // macOS virtual keyCode (kVK_*), -1 means unbound
    uint32_t modifiers = 0;    // bitmask of ModifierMask

    bool IsBound() const { return keyCode >= 0; }
    bool operator==(const KeyCombo& other) const {
        return keyCode == other.keyCode && modifiers == other.modifiers;
    }
    bool operator!=(const KeyCombo& other) const { return !(*this == other); }
};

struct PluginConfig {
    KeyCombo togglePanelKey{ 101, kModNone };    // Default: F9 (kVK_F9 = 101)
    KeyCombo cyclePrevKey{ 33, kModOption };     // Default: Option + [ (kVK_ANSI_LeftBracket = 33)
    KeyCombo cycleNextKey{ 30, kModOption };     // Default: Option + ] (kVK_ANSI_RightBracket = 30)
    bool showToast = true;

    // englishLanguageName -> direct hotkey
    std::map<std::string, KeyCombo> languageHotkeys;
    // englishLanguageNames enabled in cycle list
    std::set<std::string> cycleLanguages;
};

uint32_t NormalizeNSModifiers(uint64_t nsModifierFlags);
bool IsFunctionKeyCode(int32_t keyCode);
bool IsModifierOnlyKeyCode(int32_t keyCode);
std::string KeyComboToString(const KeyCombo& combo);

class ConfigManager {
public:
    static ConfigManager& Instance();

    std::string GetConfigFilePath() const;
    void Load(const std::vector<LanguageInfo>& supportedLanguages);
    void Save() const;
    void ResetDefaults(const std::vector<LanguageInfo>& supportedLanguages);

    PluginConfig& Config() { return config_; }
    const PluginConfig& Config() const { return config_; }

    // Clears any existing binding using `combo` (except `excludeTarget`), returning a human-readable
    // description of what was cleared (empty if no conflict).
    // Target IDs: "__panel__", "__prev__", "__next__", or "lang:<englishName>"
    std::string ClearConflictsFor(const KeyCombo& combo, const std::string& excludeTarget,
                                  const std::vector<LanguageInfo>& supportedLanguages);

    // Sets a binding for a target ID, resolves conflicts, and persists to disk.
    std::string SetBinding(const std::string& targetId, const KeyCombo& combo,
                           const std::vector<LanguageInfo>& supportedLanguages);

    // Returns the ordered list of languages currently enabled for cycling.
    std::vector<std::string> GetActiveCycleOrder(const std::vector<LanguageInfo>& supportedLanguages) const;

private:
    ConfigManager() = default;
    PluginConfig config_;
};

} // namespace disco
