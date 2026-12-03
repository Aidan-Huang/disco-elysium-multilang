#pragma once

#include <functional>
#include <string>
#include <vector>

#include "disco_bridge.h"
#include "hotkey_config.h"

namespace disco {

class OverlayUI {
public:
    static OverlayUI& Instance();

    void SetOnSwitchRequested(std::function<void(const std::string&)> cb);
    void SetOnConfigChanged(std::function<void()> cb);

    void ToggleSettingsPanel();
    void ShowSettingsPanel();
    void HideSettingsPanel();
    bool IsSettingsPanelVisible() const;

    // Key recording state
    bool IsRecordingKey() const;
    std::string GetRecordingTargetId() const;
    void StartRecording(const std::string& targetId, const std::string& targetDisplayName);
    void CancelRecording();
    void CompleteRecording(const KeyCombo& combo);

    // Refresh UI rows/badges (e.g. after switching language or editing bindings)
    void RefreshPanel();

    // Non-activating corner HUD toast
    void ShowToast(const std::string& title, const std::string& subtitle = "");

private:
    OverlayUI() = default;
};

} // namespace disco
