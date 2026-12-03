#pragma once

#include <string>
#include <vector>

namespace disco {

struct LanguageInfo {
    std::string englishName;   // Internal I2 / AssetBundle name (e.g. "English", "Chinese", "Japanese")
    std::string displayName;   // Native display name from game (e.g. "English", "简体中文", "日本語")
};

struct SwitchResult {
    bool ok = false;
    bool alreadyCurrent = false;
    bool busy = false;
    std::string message;
};

void LogInfo(const std::string& msg);
void LogError(const std::string& msg);
std::string GetSupportDirPath();

class DiscoBridge {
public:
    static DiscoBridge& Instance();

    // Must be called on the main thread. Returns true once game localization is ready.
    bool TryInitialize();
    bool IsReady() const { return ready_; }

    // All methods below must be called on the main thread after IsReady() == true.
    std::vector<LanguageInfo> GetSupportedLanguages();
    std::string GetCurrentLanguageName();
    std::string GetDisplayNameFor(const std::string& englishName) const;

    // Returns true if the player is currently typing in a Unity UI / TMP InputField.
    bool IsTypingInTextField();

    // Loads AssetBundles for target language (if needed) and switches language smoothly or directly.
    SwitchResult SwitchToLanguage(const std::string& englishName);

private:
    DiscoBridge() = default;
    void RefreshCachedLanguages();

    bool ready_ = false;
    std::vector<LanguageInfo> cachedLanguages_;
};

} // namespace disco
