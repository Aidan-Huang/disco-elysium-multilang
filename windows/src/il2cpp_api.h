#pragma once

#include <cstddef>
#include <cstdint>

struct Il2CppDomain;
struct Il2CppAssembly;
struct Il2CppImage;
struct Il2CppClass;
struct Il2CppObject;
struct Il2CppString;
struct Il2CppType;
struct Il2CppThread;
struct Il2CppException;
struct FieldInfo;
struct MethodInfo;

struct Il2CppApi {
    Il2CppDomain* (*domain_get)() = nullptr;
    const Il2CppAssembly** (*domain_get_assemblies)(const Il2CppDomain* domain, size_t* size) = nullptr;
    const Il2CppImage* (*assembly_get_image)(const Il2CppAssembly* assembly) = nullptr;
    const char* (*image_get_name)(const Il2CppImage* image) = nullptr;

    Il2CppClass* (*class_from_name)(const Il2CppImage* image, const char* namespaze, const char* name) = nullptr;
    const MethodInfo* (*class_get_method_from_name)(Il2CppClass* klass, const char* name, int argsCount) = nullptr;
    FieldInfo* (*class_get_field_from_name)(Il2CppClass* klass, const char* name) = nullptr;
    const Il2CppType* (*class_get_type)(Il2CppClass* klass) = nullptr;
    Il2CppObject* (*type_get_object)(const Il2CppType* type) = nullptr;

    void (*field_get_value)(Il2CppObject* obj, FieldInfo* field, void* value) = nullptr;
    void (*field_static_get_value)(FieldInfo* field, void* value) = nullptr;
    void (*field_static_set_value)(FieldInfo* field, void* value) = nullptr;

    Il2CppObject* (*runtime_invoke)(const MethodInfo* method, void* obj, void** params, Il2CppException** exc) = nullptr;
    Il2CppClass* (*object_get_class)(Il2CppObject* obj) = nullptr;
    void* (*object_unbox)(Il2CppObject* obj) = nullptr;

    Il2CppString* (*string_new)(const char* str) = nullptr;
    const uint16_t* (*string_chars)(Il2CppString* str) = nullptr;
    int32_t (*string_length)(Il2CppString* str) = nullptr;

    uint32_t (*array_length)(Il2CppObject* array) = nullptr;

    Il2CppThread* (*thread_current)() = nullptr;
    Il2CppThread* (*thread_attach)(Il2CppDomain* domain) = nullptr;

    void (*format_exception)(const Il2CppException* ex, char* message, int message_size) = nullptr;

    bool loaded = false;
};

Il2CppApi& GetIl2CppApi();
bool TryLoadIl2CppApi();
