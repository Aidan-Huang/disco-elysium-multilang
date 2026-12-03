#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <string>

#include "disco_bridge.h"
#include "dx11_overlay.h"

namespace {

bool IsDiscoProcess() {
    wchar_t path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (len == 0) return false;
    std::wstring s(path, len);
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    auto slash = s.find_last_of(L"\\/");
    std::wstring exe = (slash != std::wstring::npos) ? s.substr(slash + 1) : s;
    return exe.find(L"disco") != std::wstring::npos;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/) {
    switch (ul_reason_for_call) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(hModule);
            if (IsDiscoProcess()) {
                disco::StartOverlaySystem();
            }
            break;
        case DLL_PROCESS_DETACH:
            // Avoid touching COM/ImGui during process exit teardown unless dynamic unload
            break;
        default:
            break;
    }
    return TRUE;
}
