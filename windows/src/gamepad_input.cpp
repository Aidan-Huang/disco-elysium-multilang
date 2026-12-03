#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>

#include "disco_bridge.h"
#include "gamepad_input.h"

namespace disco {

namespace {

using Fn_XInputGetState = DWORD(WINAPI*)(DWORD dwUserIndex, XINPUT_STATE* pState);
Fn_XInputGetState g_xinputGetState = nullptr;

} // namespace

GamepadInput& GamepadInput::Instance() {
    static GamepadInput inst;
    return inst;
}

int GamepadInput::PopCount(uint32_t x) {
    int c = 0;
    while (x) {
        x &= (x - 1);
        ++c;
    }
    return c;
}

bool GamepadInput::Initialize() {
    if (initialized_) return g_xinputGetState != nullptr;
    initialized_ = true;

    const wchar_t* dlls[] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };
    for (const wchar_t* name : dlls) {
        HMODULE mod = LoadLibraryW(name);
        if (mod) {
            g_xinputGetState = reinterpret_cast<Fn_XInputGetState>(GetProcAddress(mod, "XInputGetState"));
            if (g_xinputGetState) {
                LogInfo("Loaded XInput gamepad backend.");
                return true;
            }
        }
    }
    LogInfo("No XInput DLL available; gamepad hotkeys disabled.");
    return false;
}

uint32_t GamepadInput::ReadCurrentButtonMask() {
    if (!g_xinputGetState) return 0;

    uint32_t combined = 0;
    for (DWORD i = 0; i < 4; ++i) {
        XINPUT_STATE st{};
        if (g_xinputGetState(i, &st) == ERROR_SUCCESS) {
            // Keep standard XInput button bits
            combined |= static_cast<uint32_t>(st.Gamepad.wButtons) & 0xF3FFu;
            if (st.Gamepad.bLeftTrigger > 128)  combined |= kPadLT;
            if (st.Gamepad.bRightTrigger > 128) combined |= kPadRT;
        }
    }
    return combined;
}

void GamepadInput::BeginRecording() {
    recording_ = true;
    recordingAccumMask_ = 0;
    // Wait until currently held buttons are released first (e.g. A button used to click the slot)
    recordingWaitingForRelease_ = (ReadCurrentButtonMask() != 0);
}

void GamepadInput::CancelRecording() {
    recording_ = false;
    recordingWaitingForRelease_ = false;
    recordingAccumMask_ = 0;
}

bool GamepadInput::PollRecording(GamepadCombo& outCombo, uint32_t& outHeldNow) {
    outHeldNow = ReadCurrentButtonMask();
    if (!recording_) return false;

    if (recordingWaitingForRelease_) {
        if (outHeldNow == 0) {
            recordingWaitingForRelease_ = false;
        }
        return false;
    }

    if (outHeldNow != 0) {
        recordingAccumMask_ |= outHeldNow;
        return false;
    }

    // All buttons released after at least one button was pressed -> commit chord!
    if (recordingAccumMask_ != 0) {
        outCombo.buttons = recordingAccumMask_;
        recording_ = false;
        recordingAccumMask_ = 0;
        prevMask_ = 0;
        firedMask_ = 0;
        return true;
    }
    return false;
}

GamepadAction GamepadInput::PollAction(const PluginConfig& cfg, bool panelVisible) {
    GamepadAction result;
    if (!cfg.enableGamepad || !g_xinputGetState || recording_) {
        return result;
    }

    uint32_t cur = ReadCurrentButtonMask();

    // Clear fired latch once any button from the fired chord is released
    if (firedMask_ != 0 && (cur & firedMask_) != firedMask_) {
        firedMask_ = 0;
    }

    if (cur == 0 || cur == prevMask_ || firedMask_ != 0) {
        prevMask_ = cur;
        return result;
    }

    // Find the longest bound chord whose buttons are all currently held AND at least one button was newly pressed
    int bestBits = 0;
    uint32_t bestMask = 0;
    GamepadAction bestAction;

    auto consider = [&](const GamepadCombo& combo, GamepadActionType type, const std::string& lang = "") {
        if (!combo.IsBound()) return;
        uint32_t m = combo.buttons;
        if ((cur & m) == m && (prevMask_ & m) != m) {
            int bits = PopCount(m);
            if (bits > bestBits) {
                bestBits = bits;
                bestMask = m;
                bestAction.type = type;
                bestAction.languageName = lang;
            }
        }
    };

    // Toggle panel always works even when panel is open
    consider(cfg.padTogglePanel, GamepadActionType::TogglePanel);

    if (!panelVisible) {
        consider(cfg.padCyclePrev, GamepadActionType::CyclePrev);
        consider(cfg.padCycleNext, GamepadActionType::CycleNext);
        for (const auto& kv : cfg.languageGamepadHotkeys) {
            consider(kv.second, GamepadActionType::DirectLanguage, kv.first);
        }
    }

    prevMask_ = cur;
    if (bestBits > 0) {
        firedMask_ = bestMask;
        return bestAction;
    }
    return result;
}

} // namespace disco
