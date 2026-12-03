#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <unordered_set>

#include "il2cpp_api.h"
#include "disco_bridge.h"

namespace {

Il2CppApi g_api;
void* g_gameAssemblyHandle = nullptr;

template <typename T>
bool LoadSym(void* handle, const char* name, T& outFn) {
    void* sym = dlsym(handle, name);
    if (!sym) {
        sym = dlsym(RTLD_DEFAULT, name);
    }
    if (!sym) {
        disco::LogError(std::string("Missing IL2CPP symbol: ") + name);
        return false;
    }
    outFn = reinterpret_cast<T>(sym);
    return true;
}

void* FindGameAssemblyHandle() {
    if (g_gameAssemblyHandle) return g_gameAssemblyHandle;

    uint32_t count = _dyld_image_count();
    for (uint32_t i = 0; i < count; ++i) {
        const char* imgName = _dyld_get_image_name(i);
        if (imgName && strstr(imgName, "GameAssembly.dylib") != nullptr) {
            g_gameAssemblyHandle = dlopen(imgName, RTLD_NOLOAD | RTLD_LAZY);
            if (g_gameAssemblyHandle) {
                disco::LogInfo(std::string("Found GameAssembly.dylib: ") + imgName);
                return g_gameAssemblyHandle;
            }
        }
    }
    return nullptr;
}

std::string Il2CppStringToUtf8(Il2CppString* str) {
    if (!str || !g_api.loaded) return "";
    int32_t len = g_api.string_length(str);
    if (len <= 0) return "";
    const uint16_t* chars = g_api.string_chars(str);
    if (!chars) return "";
    @autoreleasepool {
        NSString* ns = [[NSString alloc] initWithCharacters:chars length:static_cast<NSUInteger>(len)];
        return ns ? std::string([ns UTF8String]) : "";
    }
}

std::string FormatIl2CppException(Il2CppException* exc) {
    if (!exc || !g_api.format_exception) return "Unknown IL2CPP exception";
    char buf[1024];
    buf[0] = '\0';
    g_api.format_exception(exc, buf, sizeof(buf));
    return std::string(buf);
}

const Il2CppImage* FindImage(const char* imageName) {
    Il2CppDomain* domain = g_api.domain_get();
    if (!domain) return nullptr;
    size_t count = 0;
    const Il2CppAssembly** assemblies = g_api.domain_get_assemblies(domain, &count);
    if (!assemblies) return nullptr;
    for (size_t i = 0; i < count; ++i) {
        const Il2CppImage* img = g_api.assembly_get_image(assemblies[i]);
        if (!img) continue;
        const char* name = g_api.image_get_name(img);
        if (name && strcmp(name, imageName) == 0) {
            return img;
        }
    }
    return nullptr;
}

Il2CppClass* FindClass(const char* imageName, const char* ns, const char* className) {
    const Il2CppImage* img = FindImage(imageName);
    if (!img) return nullptr;
    return g_api.class_from_name(img, ns, className);
}

// Cached classes and methods
struct CachedRefs {
    Il2CppClass* languageListProvider = nullptr;
    const MethodInfo* llp_get_LocalizationOptions = nullptr;
    const MethodInfo* llp_get_Languages = nullptr;
    const MethodInfo* llp_Init = nullptr;

    Il2CppClass* localizationOption = nullptr;
    FieldInfo* lo_displayedOption = nullptr;
    FieldInfo* lo_englishLanguageName = nullptr;

    Il2CppClass* customLocManager = nullptr;
    const MethodInfo* clm_GetCurrentLanguageName = nullptr;
    const MethodInfo* clm_SetLanguage = nullptr;

    Il2CppClass* i2LocManager = nullptr;
    const MethodInfo* i2_get_CurrentLanguage = nullptr;

    Il2CppClass* bundleManager = nullptr;
    const MethodInfo* bm_get_Instance = nullptr;
    const MethodInfo* bm_LoadBundlesForLanguage = nullptr;

    Il2CppClass* smoothSwitch = nullptr;
    Il2CppObject* smoothSwitchSysType = nullptr;
    const MethodInfo* ss_CanSwitchLanguage = nullptr;
    const MethodInfo* ss_StartSmoothLanguageChange = nullptr;
    FieldInfo* ss_isChangingLanguage = nullptr;

    Il2CppClass* unityObject = nullptr;
    const MethodInfo* uo_FindObjectOfType = nullptr;
    const MethodInfo* uo_op_Implicit = nullptr;

    Il2CppClass* eventSystem = nullptr;
    const MethodInfo* es_get_current = nullptr;
    const MethodInfo* es_get_currentSelectedGameObject = nullptr;

    Il2CppClass* gameObject = nullptr;
    const MethodInfo* go_GetComponentByName = nullptr;

    Il2CppClass* uiInputField = nullptr;
    const MethodInfo* uiif_get_isFocused = nullptr;

    Il2CppClass* tmpInputField = nullptr;
    const MethodInfo* tmpif_get_isFocused = nullptr;

    Il2CppClass* systemArray = nullptr;
    const MethodInfo* array_GetValue_int = nullptr;

    bool resolved = false;
};

CachedRefs g_refs;
std::unordered_set<std::string> g_loadedBundleLangs;

bool IsUnityObjectAlive(Il2CppObject* obj) {
    if (!obj) return false;
    if (!g_refs.uo_op_Implicit) return true;
    Il2CppException* exc = nullptr;
    void* args[1] = { obj };
    Il2CppObject* ret = g_api.runtime_invoke(g_refs.uo_op_Implicit, nullptr, args, &exc);
    if (exc || !ret) return false;
    return *reinterpret_cast<bool*>(g_api.object_unbox(ret));
}

bool EnsureThreadAttached() {
    Il2CppDomain* domain = g_api.domain_get();
    if (!domain) return false;
    if (!g_api.thread_current()) {
        g_api.thread_attach(domain);
    }
    return true;
}

// Safely extract elements from either System.Collections.Generic.List<T> or T[]
std::vector<Il2CppObject*> ExtractCollectionElements(Il2CppObject* collection) {
    std::vector<Il2CppObject*> result;
    if (!collection) return result;

    Il2CppClass* cls = g_api.object_get_class(collection);
    if (!cls) return result;

    // Try List<T>: get_Count() + get_Item(int)
    const MethodInfo* getCount = g_api.class_get_method_from_name(cls, "get_Count", 0);
    const MethodInfo* getItem = g_api.class_get_method_from_name(cls, "get_Item", 1);
    if (getCount && getItem) {
        Il2CppException* exc = nullptr;
        Il2CppObject* countObj = g_api.runtime_invoke(getCount, collection, nullptr, &exc);
        if (!exc && countObj) {
            int32_t count = *reinterpret_cast<int32_t*>(g_api.object_unbox(countObj));
            result.reserve(count > 0 ? count : 0);
            for (int32_t i = 0; i < count; ++i) {
                void* args[1] = { &i };
                exc = nullptr;
                Il2CppObject* elem = g_api.runtime_invoke(getItem, collection, args, &exc);
                if (!exc && elem) {
                    result.push_back(elem);
                }
            }
            return result;
        }
    }

    // Fallback: System.Array via il2cpp_array_length + Array.GetValue(int)
    if (g_refs.array_GetValue_int) {
        uint32_t len = g_api.array_length(collection);
        result.reserve(len);
        for (uint32_t i = 0; i < len; ++i) {
            int32_t idx = static_cast<int32_t>(i);
            void* args[1] = { &idx };
            Il2CppException* exc = nullptr;
            Il2CppObject* elem = g_api.runtime_invoke(g_refs.array_GetValue_int, collection, args, &exc);
            if (!exc && elem) {
                result.push_back(elem);
            }
        }
    }
    return result;
}

std::string FriendlyFallbackDisplayName(const std::string& englishName) {
    if (englishName == "English") return "English";
    if (englishName == "Chinese" || englishName == "Chinese (Simplified)" || englishName == "ChineseSimplified") return "简体中文";
    if (englishName == "Chinese (Traditional)" || englishName == "Traditional Chinese" || englishName == "ChineseTraditional") return "繁體中文";
    if (englishName == "Japanese") return "日本語";
    if (englishName == "Korean") return "한국어";
    if (englishName == "French") return "Français";
    if (englishName == "German") return "Deutsch";
    if (englishName == "Spanish") return "Español";
    if (englishName == "Portuguese" || englishName == "Portuguese (Brazil)") return "Português";
    if (englishName == "Russian") return "Русский";
    if (englishName == "Polish") return "Polski";
    if (englishName == "Turkish") return "Türkçe";
    if (englishName == "Arabic") return "العربية";
    return englishName;
}

bool ResolveRefs() {
    if (g_refs.resolved) return true;

    g_refs.languageListProvider = FindClass("Assembly-CSharp.dll", "", "LanguageListProvider");
    g_refs.localizationOption = FindClass("Assembly-CSharp.dll", "LocalizationCustomSystem", "LocalizationOption");
    g_refs.customLocManager = FindClass("Assembly-CSharp.dll", "LocalizationCustomSystem", "LocalizationManager");
    g_refs.bundleManager = FindClass("Assembly-CSharp.dll", "I2.Loc", "LocalizationAssetBundlesManager");
    g_refs.smoothSwitch = FindClass("Assembly-CSharp.dll", "LocalizationCustomSystem", "SmoothLanguageSwitch");
    g_refs.i2LocManager = FindClass("l2Localization.dll", "I2.Loc", "LocalizationManager");
    g_refs.unityObject = FindClass("UnityEngine.CoreModule.dll", "UnityEngine", "Object");
    g_refs.gameObject = FindClass("UnityEngine.CoreModule.dll", "UnityEngine", "GameObject");
    g_refs.eventSystem = FindClass("UnityEngine.UI.dll", "UnityEngine.EventSystems", "EventSystem");
    g_refs.uiInputField = FindClass("UnityEngine.UI.dll", "UnityEngine.UI", "InputField");
    g_refs.tmpInputField = FindClass("Unity.TextMeshPro.dll", "TMPro", "TMP_InputField");
    g_refs.systemArray = FindClass("mscorlib.dll", "System", "Array");

    if (!g_refs.languageListProvider || !g_refs.customLocManager || !g_refs.bundleManager) {
        return false;
    }

    g_refs.llp_get_LocalizationOptions = g_api.class_get_method_from_name(g_refs.languageListProvider, "get_LocalizationOptions", 0);
    g_refs.llp_get_Languages = g_api.class_get_method_from_name(g_refs.languageListProvider, "get_Languages", 0);
    g_refs.llp_Init = g_api.class_get_method_from_name(g_refs.languageListProvider, "Init", 0);

    if (g_refs.localizationOption) {
        g_refs.lo_displayedOption = g_api.class_get_field_from_name(g_refs.localizationOption, "displayedOption");
        g_refs.lo_englishLanguageName = g_api.class_get_field_from_name(g_refs.localizationOption, "englishLanguageName");
    }

    g_refs.clm_GetCurrentLanguageName = g_api.class_get_method_from_name(g_refs.customLocManager, "GetCurrentLanguageName", 0);
    g_refs.clm_SetLanguage = g_api.class_get_method_from_name(g_refs.customLocManager, "SetLanguage", 1);

    if (g_refs.i2LocManager) {
        g_refs.i2_get_CurrentLanguage = g_api.class_get_method_from_name(g_refs.i2LocManager, "get_CurrentLanguage", 0);
    }

    g_refs.bm_get_Instance = g_api.class_get_method_from_name(g_refs.bundleManager, "get_Instance", 0);
    g_refs.bm_LoadBundlesForLanguage = g_api.class_get_method_from_name(g_refs.bundleManager, "LoadBundlesForLanguage", 1);

    if (g_refs.smoothSwitch) {
        const Il2CppType* ssType = g_api.class_get_type(g_refs.smoothSwitch);
        if (ssType) {
            g_refs.smoothSwitchSysType = g_api.type_get_object(ssType);
        }
        g_refs.ss_CanSwitchLanguage = g_api.class_get_method_from_name(g_refs.smoothSwitch, "CanSwitchLanguage", 0);
        g_refs.ss_StartSmoothLanguageChange = g_api.class_get_method_from_name(g_refs.smoothSwitch, "StartSmoothLanguageChange", 1);
        g_refs.ss_isChangingLanguage = g_api.class_get_field_from_name(g_refs.smoothSwitch, "isChangingLanguage");
    }

    if (g_refs.unityObject) {
        g_refs.uo_FindObjectOfType = g_api.class_get_method_from_name(g_refs.unityObject, "FindObjectOfType", 1);
        g_refs.uo_op_Implicit = g_api.class_get_method_from_name(g_refs.unityObject, "op_Implicit", 1);
    }

    if (g_refs.eventSystem) {
        g_refs.es_get_current = g_api.class_get_method_from_name(g_refs.eventSystem, "get_current", 0);
        g_refs.es_get_currentSelectedGameObject = g_api.class_get_method_from_name(g_refs.eventSystem, "get_currentSelectedGameObject", 0);
    }

    if (g_refs.gameObject) {
        g_refs.go_GetComponentByName = g_api.class_get_method_from_name(g_refs.gameObject, "GetComponentByName", 1);
    }

    if (g_refs.uiInputField) {
        g_refs.uiif_get_isFocused = g_api.class_get_method_from_name(g_refs.uiInputField, "get_isFocused", 0);
    }

    if (g_refs.tmpInputField) {
        g_refs.tmpif_get_isFocused = g_api.class_get_method_from_name(g_refs.tmpInputField, "get_isFocused", 0);
    }

    if (g_refs.systemArray) {
        g_refs.array_GetValue_int = g_api.class_get_method_from_name(g_refs.systemArray, "GetValue", 1);
    }

    g_refs.resolved = (g_refs.clm_SetLanguage != nullptr && g_refs.bm_get_Instance != nullptr && g_refs.bm_LoadBundlesForLanguage != nullptr);
    if (g_refs.resolved) {
        disco::LogInfo("Resolved all core Disco Elysium IL2CPP references.");
    }
    return g_refs.resolved;
}

std::mutex g_logMutex;
FILE* g_logFile = nullptr;

void WriteLogLine(const char* level, const std::string& msg) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (!g_logFile) {
        std::string dir = disco::GetSupportDirPath();
        std::string logPath = dir + "/plugin.log";
        g_logFile = fopen(logPath.c_str(), "a");
    }
    time_t now = time(nullptr);
    struct tm tmNow;
    localtime_r(&now, &tmNow);
    char ts[32];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmNow);
    if (g_logFile) {
        fprintf(g_logFile, "[%s] [%s] %s\n", ts, level, msg.c_str());
        fflush(g_logFile);
    }
}

} // namespace

Il2CppApi& GetIl2CppApi() {
    return g_api;
}

bool TryLoadIl2CppApi() {
    if (g_api.loaded) return true;

    void* handle = FindGameAssemblyHandle();
    if (!handle) return false;

    bool ok = true;
    ok &= LoadSym(handle, "il2cpp_domain_get", g_api.domain_get);
    ok &= LoadSym(handle, "il2cpp_domain_get_assemblies", g_api.domain_get_assemblies);
    ok &= LoadSym(handle, "il2cpp_assembly_get_image", g_api.assembly_get_image);
    ok &= LoadSym(handle, "il2cpp_image_get_name", g_api.image_get_name);
    ok &= LoadSym(handle, "il2cpp_class_from_name", g_api.class_from_name);
    ok &= LoadSym(handle, "il2cpp_class_get_method_from_name", g_api.class_get_method_from_name);
    ok &= LoadSym(handle, "il2cpp_class_get_field_from_name", g_api.class_get_field_from_name);
    ok &= LoadSym(handle, "il2cpp_class_get_type", g_api.class_get_type);
    ok &= LoadSym(handle, "il2cpp_type_get_object", g_api.type_get_object);
    ok &= LoadSym(handle, "il2cpp_field_get_value", g_api.field_get_value);
    ok &= LoadSym(handle, "il2cpp_field_static_get_value", g_api.field_static_get_value);
    ok &= LoadSym(handle, "il2cpp_field_static_set_value", g_api.field_static_set_value);
    ok &= LoadSym(handle, "il2cpp_runtime_invoke", g_api.runtime_invoke);
    ok &= LoadSym(handle, "il2cpp_object_get_class", g_api.object_get_class);
    ok &= LoadSym(handle, "il2cpp_object_unbox", g_api.object_unbox);
    ok &= LoadSym(handle, "il2cpp_string_new", g_api.string_new);
    ok &= LoadSym(handle, "il2cpp_string_chars", g_api.string_chars);
    ok &= LoadSym(handle, "il2cpp_string_length", g_api.string_length);
    ok &= LoadSym(handle, "il2cpp_array_length", g_api.array_length);
    ok &= LoadSym(handle, "il2cpp_thread_current", g_api.thread_current);
    ok &= LoadSym(handle, "il2cpp_thread_attach", g_api.thread_attach);
    ok &= LoadSym(handle, "il2cpp_format_exception", g_api.format_exception);

    g_api.loaded = ok;
    if (ok) {
        disco::LogInfo("Loaded all IL2CPP C API functions.");
    }
    return ok;
}

namespace disco {

std::string GetSupportDirPath() {
    @autoreleasepool {
        NSArray<NSString*>* paths = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
        NSString* base = paths.firstObject ?: NSTemporaryDirectory();
        NSString* dir = [base stringByAppendingPathComponent:@"DiscoMultiLang"];
        [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
        return std::string([dir UTF8String]);
    }
}

void LogInfo(const std::string& msg) {
    WriteLogLine("INFO", msg);
}

void LogError(const std::string& msg) {
    WriteLogLine("ERROR", msg);
}

DiscoBridge& DiscoBridge::Instance() {
    static DiscoBridge inst;
    return inst;
}

bool DiscoBridge::TryInitialize() {
    if (ready_) return true;
    if (!TryLoadIl2CppApi()) return false;
    if (!EnsureThreadAttached()) return false;
    if (!ResolveRefs()) return false;

    // Wait until LocalizationAssetBundlesManager.Instance is instantiated by the game.
    Il2CppException* exc = nullptr;
    Il2CppObject* bmInst = g_api.runtime_invoke(g_refs.bm_get_Instance, nullptr, nullptr, &exc);
    if (exc || !IsUnityObjectAlive(bmInst)) {
        return false;
    }

    // Also wait until current language is non-empty (I2 + game startup initialized).
    std::string cur = GetCurrentLanguageName();
    if (cur.empty()) {
        return false;
    }

    RefreshCachedLanguages();
    if (cachedLanguages_.empty()) {
        return false;
    }

    g_loadedBundleLangs.insert(cur);
    ready_ = true;
    LogInfo("DiscoBridge ready! Current language: '" + cur + "', total languages: " + std::to_string(cachedLanguages_.size()));
    for (const auto& lang : cachedLanguages_) {
        LogInfo("  Language: englishName='" + lang.englishName + "', displayName='" + lang.displayName + "'");
    }
    return true;
}

void DiscoBridge::RefreshCachedLanguages() {
    cachedLanguages_.clear();
    if (!EnsureThreadAttached()) return;

    // 1. Prefer LanguageListProvider.LocalizationOptions (gives both englishLanguageName and displayedOption)
    if (g_refs.llp_get_LocalizationOptions && g_refs.lo_englishLanguageName && g_refs.lo_displayedOption) {
        Il2CppException* exc = nullptr;
        Il2CppObject* opts = g_api.runtime_invoke(g_refs.llp_get_LocalizationOptions, nullptr, nullptr, &exc);
        if (exc) {
            LogError("get_LocalizationOptions exception: " + FormatIl2CppException(exc));
        } else if (opts) {
            auto elems = ExtractCollectionElements(opts);
            for (Il2CppObject* opt : elems) {
                Il2CppString* engStr = nullptr;
                Il2CppString* dispStr = nullptr;
                g_api.field_get_value(opt, g_refs.lo_englishLanguageName, &engStr);
                g_api.field_get_value(opt, g_refs.lo_displayedOption, &dispStr);
                std::string eng = Il2CppStringToUtf8(engStr);
                std::string disp = Il2CppStringToUtf8(dispStr);
                if (!eng.empty()) {
                    // Game stores Arabic displayedOption as pre-reversed presentation forms for Unity;
                    // macOS AppKit natively shapes standard Unicode RTL Arabic.
                    if (eng == "Arabic") {
                        disp = "العربية";
                    } else if (disp.empty()) {
                        disp = FriendlyFallbackDisplayName(eng);
                    }
                    cachedLanguages_.push_back({ eng, disp });
                }
            }
        }
    }

    // 2. Fallback: LanguageListProvider.Languages
    if (cachedLanguages_.empty() && g_refs.llp_get_Languages) {
        Il2CppException* exc = nullptr;
        Il2CppObject* langs = g_api.runtime_invoke(g_refs.llp_get_Languages, nullptr, nullptr, &exc);
        if (exc) {
            LogError("get_Languages exception: " + FormatIl2CppException(exc));
        } else if (langs) {
            auto elems = ExtractCollectionElements(langs);
            for (Il2CppObject* elem : elems) {
                std::string eng = Il2CppStringToUtf8(reinterpret_cast<Il2CppString*>(elem));
                if (!eng.empty()) {
                    cachedLanguages_.push_back({ eng, FriendlyFallbackDisplayName(eng) });
                }
            }
        }
    }
}

std::vector<LanguageInfo> DiscoBridge::GetSupportedLanguages() {
    if (cachedLanguages_.empty() && g_refs.resolved) {
        RefreshCachedLanguages();
    }
    return cachedLanguages_;
}

std::string DiscoBridge::GetCurrentLanguageName() {
    if (!EnsureThreadAttached()) return "";
    Il2CppException* exc = nullptr;
    if (g_refs.clm_GetCurrentLanguageName) {
        Il2CppObject* res = g_api.runtime_invoke(g_refs.clm_GetCurrentLanguageName, nullptr, nullptr, &exc);
        if (!exc && res) {
            std::string s = Il2CppStringToUtf8(reinterpret_cast<Il2CppString*>(res));
            if (!s.empty()) return s;
        }
    }
    if (g_refs.i2_get_CurrentLanguage) {
        exc = nullptr;
        Il2CppObject* res = g_api.runtime_invoke(g_refs.i2_get_CurrentLanguage, nullptr, nullptr, &exc);
        if (!exc && res) {
            return Il2CppStringToUtf8(reinterpret_cast<Il2CppString*>(res));
        }
    }
    return "";
}

std::string DiscoBridge::GetDisplayNameFor(const std::string& englishName) const {
    for (const auto& l : cachedLanguages_) {
        if (l.englishName == englishName) {
            return l.displayName;
        }
    }
    return FriendlyFallbackDisplayName(englishName);
}

bool DiscoBridge::IsTypingInTextField() {
    if (!ready_ || !EnsureThreadAttached()) return false;
    if (!g_refs.es_get_current || !g_refs.es_get_currentSelectedGameObject || !g_refs.go_GetComponentByName) {
        return false;
    }

    Il2CppException* exc = nullptr;
    Il2CppObject* es = g_api.runtime_invoke(g_refs.es_get_current, nullptr, nullptr, &exc);
    if (exc || !IsUnityObjectAlive(es)) return false;

    exc = nullptr;
    Il2CppObject* selectedGo = g_api.runtime_invoke(g_refs.es_get_currentSelectedGameObject, es, nullptr, &exc);
    if (exc || !IsUnityObjectAlive(selectedGo)) return false;

    // Check TMPro.TMP_InputField
    if (g_refs.tmpif_get_isFocused) {
        Il2CppString* nameStr = g_api.string_new("TMP_InputField");
        void* args[1] = { nameStr };
        exc = nullptr;
        Il2CppObject* comp = g_api.runtime_invoke(g_refs.go_GetComponentByName, selectedGo, args, &exc);
        if (!exc && IsUnityObjectAlive(comp)) {
            exc = nullptr;
            Il2CppObject* focusedObj = g_api.runtime_invoke(g_refs.tmpif_get_isFocused, comp, nullptr, &exc);
            if (!exc && focusedObj && *reinterpret_cast<bool*>(g_api.object_unbox(focusedObj))) {
                return true;
            }
        }
    }

    // Check UnityEngine.UI.InputField
    if (g_refs.uiif_get_isFocused) {
        Il2CppString* nameStr = g_api.string_new("InputField");
        void* args[1] = { nameStr };
        exc = nullptr;
        Il2CppObject* comp = g_api.runtime_invoke(g_refs.go_GetComponentByName, selectedGo, args, &exc);
        if (!exc && IsUnityObjectAlive(comp)) {
            exc = nullptr;
            Il2CppObject* focusedObj = g_api.runtime_invoke(g_refs.uiif_get_isFocused, comp, nullptr, &exc);
            if (!exc && focusedObj && *reinterpret_cast<bool*>(g_api.object_unbox(focusedObj))) {
                return true;
            }
        }
    }

    return false;
}

SwitchResult DiscoBridge::SwitchToLanguage(const std::string& englishName) {
    SwitchResult res;
    if (!ready_ || !EnsureThreadAttached()) {
        res.message = "游戏尚未完成初始化";
        return res;
    }
    if (englishName.empty()) {
        res.message = "目标语言为空";
        return res;
    }

    std::string current = GetCurrentLanguageName();
    if (current == englishName) {
        res.ok = true;
        res.alreadyCurrent = true;
        res.message = GetDisplayNameFor(englishName);
        return res;
    }

    // Step 1: Ensure AssetBundles (fonts, images, lockits) are loaded for target language.
    Il2CppException* exc = nullptr;
    Il2CppObject* bmInst = g_api.runtime_invoke(g_refs.bm_get_Instance, nullptr, nullptr, &exc);
    if (exc) {
        LogError("get_Instance exception: " + FormatIl2CppException(exc));
        res.message = "无法获取资源管理器";
        return res;
    }
    if (IsUnityObjectAlive(bmInst)) {
        Il2CppString* langStr = g_api.string_new(englishName.c_str());
        void* args[1] = { langStr };
        exc = nullptr;
        g_api.runtime_invoke(g_refs.bm_LoadBundlesForLanguage, bmInst, args, &exc);
        if (exc) {
            LogError("LoadBundlesForLanguage('" + englishName + "') exception: " + FormatIl2CppException(exc));
            // Continue anyway if bundle was already loaded; otherwise report failure only if switch fails.
        } else {
            g_loadedBundleLangs.insert(englishName);
        }
    }

    // Step 2: Prefer SmoothLanguageSwitch if present in scene and ready.
    bool usedSmooth = false;
    if (g_refs.uo_FindObjectOfType && g_refs.smoothSwitchSysType && g_refs.ss_StartSmoothLanguageChange) {
        void* findArgs[1] = { g_refs.smoothSwitchSysType };
        exc = nullptr;
        Il2CppObject* swObj = g_api.runtime_invoke(g_refs.uo_FindObjectOfType, nullptr, findArgs, &exc);
        if (!exc && IsUnityObjectAlive(swObj)) {
            bool isChanging = false;
            if (g_refs.ss_isChangingLanguage) {
                g_api.field_get_value(swObj, g_refs.ss_isChangingLanguage, &isChanging);
            }
            if (isChanging) {
                res.busy = true;
                res.message = "正在切换语言中…";
                return res;
            }

            bool canSwitch = true;
            if (g_refs.ss_CanSwitchLanguage) {
                exc = nullptr;
                Il2CppObject* canObj = g_api.runtime_invoke(g_refs.ss_CanSwitchLanguage, swObj, nullptr, &exc);
                if (!exc && canObj) {
                    canSwitch = *reinterpret_cast<bool*>(g_api.object_unbox(canObj));
                }
            }

            if (canSwitch) {
                Il2CppString* langStr = g_api.string_new(englishName.c_str());
                void* swArgs[1] = { langStr };
                exc = nullptr;
                g_api.runtime_invoke(g_refs.ss_StartSmoothLanguageChange, swObj, swArgs, &exc);
                if (!exc) {
                    usedSmooth = true;
                    LogInfo("Switched language (smooth) -> " + englishName);
                } else {
                    LogError("StartSmoothLanguageChange exception: " + FormatIl2CppException(exc));
                }
            }
        }
    }

    // Step 3: Fallback (main menu or when SmoothLanguageSwitch isn't active) -> LocalizationManager.SetLanguage
    if (!usedSmooth) {
        Il2CppString* langStr = g_api.string_new(englishName.c_str());
        void* setArgs[1] = { langStr };
        exc = nullptr;
        g_api.runtime_invoke(g_refs.clm_SetLanguage, nullptr, setArgs, &exc);
        if (exc) {
            std::string err = FormatIl2CppException(exc);
            LogError("SetLanguage('" + englishName + "') exception: " + err);
            res.message = "切换失败: " + err;
            return res;
        }
        LogInfo("Switched language (direct) -> " + englishName);
    }

    res.ok = true;
    res.message = GetDisplayNameFor(englishName);
    return res;
}

} // namespace disco
