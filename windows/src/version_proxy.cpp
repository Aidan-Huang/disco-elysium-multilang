#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {

INIT_ONCE g_proxyInitOnce = INIT_ONCE_STATIC_INIT;
HMODULE g_realVersionDll = nullptr;

using Fn_GetFileVersionInfoA = BOOL(WINAPI*)(LPCSTR, DWORD, DWORD, LPVOID);
using Fn_GetFileVersionInfoByHandle = int(WINAPI*)(int, LPCWSTR, int, int);
using Fn_GetFileVersionInfoExA = BOOL(WINAPI*)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
using Fn_GetFileVersionInfoExW = BOOL(WINAPI*)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
using Fn_GetFileVersionInfoSizeA = DWORD(WINAPI*)(LPCSTR, LPDWORD);
using Fn_GetFileVersionInfoSizeExA = DWORD(WINAPI*)(DWORD, LPCSTR, LPDWORD);
using Fn_GetFileVersionInfoSizeExW = DWORD(WINAPI*)(DWORD, LPCWSTR, LPDWORD);
using Fn_GetFileVersionInfoSizeW = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
using Fn_GetFileVersionInfoW = BOOL(WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
using Fn_VerFindFileA = DWORD(WINAPI*)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT);
using Fn_VerFindFileW = DWORD(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
using Fn_VerInstallFileA = DWORD(WINAPI*)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
using Fn_VerInstallFileW = DWORD(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
using Fn_VerLanguageNameA = DWORD(WINAPI*)(DWORD, LPSTR, DWORD);
using Fn_VerLanguageNameW = DWORD(WINAPI*)(DWORD, LPWSTR, DWORD);
using Fn_VerQueryValueA = BOOL(WINAPI*)(LPCVOID, LPCSTR, LPVOID*, PUINT);
using Fn_VerQueryValueW = BOOL(WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);

struct RealVersionFuncs {
    Fn_GetFileVersionInfoA GetFileVersionInfoA = nullptr;
    Fn_GetFileVersionInfoByHandle GetFileVersionInfoByHandle = nullptr;
    Fn_GetFileVersionInfoExA GetFileVersionInfoExA = nullptr;
    Fn_GetFileVersionInfoExW GetFileVersionInfoExW = nullptr;
    Fn_GetFileVersionInfoSizeA GetFileVersionInfoSizeA = nullptr;
    Fn_GetFileVersionInfoSizeExA GetFileVersionInfoSizeExA = nullptr;
    Fn_GetFileVersionInfoSizeExW GetFileVersionInfoSizeExW = nullptr;
    Fn_GetFileVersionInfoSizeW GetFileVersionInfoSizeW = nullptr;
    Fn_GetFileVersionInfoW GetFileVersionInfoW = nullptr;
    Fn_VerFindFileA VerFindFileA = nullptr;
    Fn_VerFindFileW VerFindFileW = nullptr;
    Fn_VerInstallFileA VerInstallFileA = nullptr;
    Fn_VerInstallFileW VerInstallFileW = nullptr;
    Fn_VerLanguageNameA VerLanguageNameA = nullptr;
    Fn_VerLanguageNameW VerLanguageNameW = nullptr;
    Fn_VerQueryValueA VerQueryValueA = nullptr;
    Fn_VerQueryValueW VerQueryValueW = nullptr;
};

RealVersionFuncs g_fn;

BOOL CALLBACK InitRealVersionDll(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t sysDir[MAX_PATH] = {};
    UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH - 16) {
        return TRUE;
    }
    wcscat_s(sysDir, L"\\version.dll");
    g_realVersionDll = LoadLibraryW(sysDir);
    if (!g_realVersionDll) {
        return TRUE;
    }

#define LOAD_VF(name) g_fn.name = reinterpret_cast<Fn_##name>(GetProcAddress(g_realVersionDll, #name))
    LOAD_VF(GetFileVersionInfoA);
    LOAD_VF(GetFileVersionInfoByHandle);
    LOAD_VF(GetFileVersionInfoExA);
    LOAD_VF(GetFileVersionInfoExW);
    LOAD_VF(GetFileVersionInfoSizeA);
    LOAD_VF(GetFileVersionInfoSizeExA);
    LOAD_VF(GetFileVersionInfoSizeExW);
    LOAD_VF(GetFileVersionInfoSizeW);
    LOAD_VF(GetFileVersionInfoW);
    LOAD_VF(VerFindFileA);
    LOAD_VF(VerFindFileW);
    LOAD_VF(VerInstallFileA);
    LOAD_VF(VerInstallFileW);
    LOAD_VF(VerLanguageNameA);
    LOAD_VF(VerLanguageNameW);
    LOAD_VF(VerQueryValueA);
    LOAD_VF(VerQueryValueW);
#undef LOAD_VF

    return TRUE;
}

void EnsureRealVersionLoaded() {
    InitOnceExecuteOnce(&g_proxyInitOnce, InitRealVersionDll, nullptr, nullptr);
}

} // namespace

extern "C" {

BOOL WINAPI Proxy_GetFileVersionInfoA(LPCSTR a, DWORD b, DWORD c, LPVOID d) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoA ? g_fn.GetFileVersionInfoA(a, b, c, d) : FALSE;
}

int WINAPI Proxy_GetFileVersionInfoByHandle(int a, LPCWSTR b, int c, int d) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoByHandle ? g_fn.GetFileVersionInfoByHandle(a, b, c, d) : 0;
}

BOOL WINAPI Proxy_GetFileVersionInfoExA(DWORD a, LPCSTR b, DWORD c, DWORD d, LPVOID e) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoExA ? g_fn.GetFileVersionInfoExA(a, b, c, d, e) : FALSE;
}

BOOL WINAPI Proxy_GetFileVersionInfoExW(DWORD a, LPCWSTR b, DWORD c, DWORD d, LPVOID e) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoExW ? g_fn.GetFileVersionInfoExW(a, b, c, d, e) : FALSE;
}

DWORD WINAPI Proxy_GetFileVersionInfoSizeA(LPCSTR a, LPDWORD b) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoSizeA ? g_fn.GetFileVersionInfoSizeA(a, b) : 0;
}

DWORD WINAPI Proxy_GetFileVersionInfoSizeExA(DWORD a, LPCSTR b, LPDWORD c) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoSizeExA ? g_fn.GetFileVersionInfoSizeExA(a, b, c) : 0;
}

DWORD WINAPI Proxy_GetFileVersionInfoSizeExW(DWORD a, LPCWSTR b, LPDWORD c) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoSizeExW ? g_fn.GetFileVersionInfoSizeExW(a, b, c) : 0;
}

DWORD WINAPI Proxy_GetFileVersionInfoSizeW(LPCWSTR a, LPDWORD b) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoSizeW ? g_fn.GetFileVersionInfoSizeW(a, b) : 0;
}

BOOL WINAPI Proxy_GetFileVersionInfoW(LPCWSTR a, DWORD b, DWORD c, LPVOID d) {
    EnsureRealVersionLoaded();
    return g_fn.GetFileVersionInfoW ? g_fn.GetFileVersionInfoW(a, b, c, d) : FALSE;
}

DWORD WINAPI Proxy_VerFindFileA(DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h) {
    EnsureRealVersionLoaded();
    return g_fn.VerFindFileA ? g_fn.VerFindFileA(a, b, c, d, e, f, g, h) : 0;
}

DWORD WINAPI Proxy_VerFindFileW(DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h) {
    EnsureRealVersionLoaded();
    return g_fn.VerFindFileW ? g_fn.VerFindFileW(a, b, c, d, e, f, g, h) : 0;
}

DWORD WINAPI Proxy_VerInstallFileA(DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPCSTR e, LPCSTR f, LPSTR g, PUINT h) {
    EnsureRealVersionLoaded();
    return g_fn.VerInstallFileA ? g_fn.VerInstallFileA(a, b, c, d, e, f, g, h) : 0;
}

DWORD WINAPI Proxy_VerInstallFileW(DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPCWSTR e, LPCWSTR f, LPWSTR g, PUINT h) {
    EnsureRealVersionLoaded();
    return g_fn.VerInstallFileW ? g_fn.VerInstallFileW(a, b, c, d, e, f, g, h) : 0;
}

DWORD WINAPI Proxy_VerLanguageNameA(DWORD a, LPSTR b, DWORD c) {
    EnsureRealVersionLoaded();
    return g_fn.VerLanguageNameA ? g_fn.VerLanguageNameA(a, b, c) : 0;
}

DWORD WINAPI Proxy_VerLanguageNameW(DWORD a, LPWSTR b, DWORD c) {
    EnsureRealVersionLoaded();
    return g_fn.VerLanguageNameW ? g_fn.VerLanguageNameW(a, b, c) : 0;
}

BOOL WINAPI Proxy_VerQueryValueA(LPCVOID a, LPCSTR b, LPVOID* c, PUINT d) {
    EnsureRealVersionLoaded();
    return g_fn.VerQueryValueA ? g_fn.VerQueryValueA(a, b, c, d) : FALSE;
}

BOOL WINAPI Proxy_VerQueryValueW(LPCVOID a, LPCWSTR b, LPVOID* c, PUINT d) {
    EnsureRealVersionLoaded();
    return g_fn.VerQueryValueW ? g_fn.VerQueryValueW(a, b, c, d) : FALSE;
}

} // extern "C"
