#pragma once

#include <cstdint>
#include <string>

#include "hotkey_config.h"

namespace disco {

enum class GamepadActionType {
    None,
    TogglePanel,
    CyclePrev,
    CycleNext,
    DirectLanguage,
};

struct GamepadAction {
    GamepadActionType type = GamepadActionType::None;
    std::string languageName;
};

class GamepadInput {
public:
    static GamepadInput& Instance();

    bool Initialize();
    uint32_t ReadCurrentButtonMask();

    // Recording mode: captures peak union of buttons pressed until all released.
    void BeginRecording();
    void CancelRecording();
    // Returns true when recording finished and fills `outCombo`.
    bool PollRecording(GamepadCombo& outCombo, uint32_t& outHeldNow);

    // Normal mode: edge-triggered chord matching (returns longest matching newly-completed chord).
    GamepadAction PollAction(const PluginConfig& cfg, bool panelVisible);

private:
    GamepadInput() = default;
    static int PopCount(uint32_t x);

    bool initialized_ = false;
    bool recording_ = false;
    bool recordingWaitingForRelease_ = false;
    uint32_t recordingAccumMask_ = 0;

    uint32_t prevMask_ = 0;
    uint32_t firedMask_ = 0;
};

} // namespace disco
