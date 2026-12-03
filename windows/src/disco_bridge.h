#pragma once

#include <string>
#include <vector>

namespace disco {

struct LanguageInfo {
    std::string englishName;   // Internal I2 / AssetBundle name (e.g. "English", "Chinese", "Japanese")
    std::string displayName;   // Native display name (UTF-8)
};

struct SwitchResult {
    bool ok = false;
    bool alreadyCurrent = false;
    bool busy = false;
    std::string message;
};

void LogInfo(const std::string& msg);
void LogError(const std::string& msg);
std::string GetSupportDirPathUtf8();
std::wstring GetSupportDirPathWide();

class DiscoBridge {
public:
    static DiscoBridge& Instance();

    // Must be called on Unity's main thread (e.g. WndProc timer).
    bool TryInitialize();
    bool IsReady() const { return ready_; }

    std::vector<LanguageInfo> GetSupportedLanguages();
    std::string GetCurrentLanguageName();
    std::string GetDisplayNameFor(const std::string& englishName) const;

    bool IsTypingInTextField();
    SwitchResult SwitchToLanguage(const std::string& englishName);

private:
    DiscoBridge() = default;
    void RefreshCachedLanguages();

    bool ready_ = false;
    std::vector<LanguageInfo> cachedLanguages_;
};

} // namespace disco
