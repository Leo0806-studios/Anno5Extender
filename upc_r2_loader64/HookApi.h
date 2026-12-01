#pragma once

#include <Windows.h>
#include <stdint.h>

// Versioned POD ABI. Callbacks are observers: arguments/result are not mutable.
// Only the reviewed UPC_Update profile is initially admitted. Init stays on its
// dedicated lifecycle path; a known export ID does not imply a known signature.
enum {
    A5PROXY_HOOK_ABI_VERSION = 1,
    A5PROXY_FUNCTION_INIT = 31,
    A5PROXY_FUNCTION_UPDATE = 97,
    A5PROXY_SIGNATURE_UNKNOWN = 0,
    A5PROXY_SIGNATURE_UPDATE_CONTEXT_I32 = 1,
    A5PROXY_CAP_OBSERVABLE = 1,
    A5PROXY_CAP_LIFECYCLE_SPECIAL = 2,
    A5PROXY_CAP_DRAINING = 4,
    A5PROXY_HOOKS_PER_FUNCTION = 32
};

#pragma pack(push, 8)
typedef struct A5ProxyUpdateArgs {
    void* context; // Borrowed opaque SDK context; not owned/retained by the API.
} A5ProxyUpdateArgs;

typedef void(__cdecl* A5ProxyRawHook)(void);
typedef void(__cdecl* A5ProxyUpdatePreHook)(const A5ProxyUpdateArgs*, void* userData);
typedef void(__cdecl* A5ProxyUpdatePostHook)(const A5ProxyUpdateArgs*, int32_t result, void* userData);

typedef struct A5ProxyHookRegistration {
    uint32_t size;
    uint32_t abiVersion;
    uint32_t functionId;
    uint32_t signature;
    GUID uid; // Unique within functionId; remains reserved while retiring.
    A5ProxyRawHook pre;
    A5ProxyRawHook post;
    void* userData;
} A5ProxyHookRegistration;

typedef struct A5ProxyHookFunctionInfo {
    uint32_t size;
    uint32_t abiVersion;
    uint32_t functionId;
    uint32_t signature;
    uint32_t capabilities;
    uint32_t capacity;
    uint32_t activeRegistrations;
    uint32_t retiringRegistrations;
    char name[64];
} A5ProxyHookFunctionInfo;
#pragma pack(pop)

#ifdef __cplusplus
extern "C" {
#endif

// Return explicit Win32 status codes without changing caller LastError.
// Register: NOT_SUPPORTED for unreviewed profiles/Init; ALREADY_EXISTS for the
// same function+UUID (including retiring); NO_SYSTEM_RESOURCES at fixed capacity.
// Register is control-plane only: ERROR_BUSY from an SDK/pre/post call scope.
DWORD __cdecl A5Proxy_RegisterHook(const A5ProxyHookRegistration* registration);

// Logical removal immediately stops admission into future whole-call snapshots.
// ERROR_BUSY means retain userData and the caller's own module reference, and
// retry later outside SDK/pre/post callbacks. Only final ERROR_SUCCESS permits
// freeing userData/module. A current snapshot still invokes its paired post.
// ERROR_NOT_FOUND does not count as that final success for a pending removal.
// Serialize control-plane operations for a given function+UUID; do not reuse it
// until final success, and retain the caller's own module reference through return.
DWORD __cdecl A5Proxy_UnregisterHook(uint32_t functionId, const GUID* uid);

// Caller initializes size and abiVersion. IDs1..101 describe the retained export
// inventory; only capability OBSERVABLE admits registrations. No pointers cross
// the output ABI. Init reports LIFECYCLE_SPECIAL and cannot be observed here.
DWORD __cdecl A5Proxy_GetFunctionInfo(uint32_t functionId, A5ProxyHookFunctionInfo* info);

typedef DWORD(__cdecl* A5ProxyRegisterHookFunction)(const A5ProxyHookRegistration*);
typedef DWORD(__cdecl* A5ProxyUnregisterHookFunction)(uint32_t, const GUID*);
typedef DWORD(__cdecl* A5ProxyGetFunctionInfoFunction)(uint32_t, A5ProxyHookFunctionInfo*);

#ifdef __cplusplus
} // extern "C"

namespace Anno5Proxy::Hooks {
static_assert(sizeof(void*) == 8, "The proxy hook ABI is x64 only");
static_assert(sizeof(A5ProxyUpdateArgs) == 8);
static_assert(sizeof(A5ProxyHookRegistration) == 56);
static_assert(sizeof(A5ProxyHookFunctionInfo) == 96);
using UpdateArgs = A5ProxyUpdateArgs;
using UpdatePre = A5ProxyUpdatePreHook;
using UpdatePost = A5ProxyUpdatePostHook;
using Registration = A5ProxyHookRegistration;
using FunctionInfo = A5ProxyHookFunctionInfo;

inline Registration MakeUpdateRegistration(
    const GUID& uid, UpdatePre pre, UpdatePost post, void* userData = nullptr) noexcept {
    Registration result{};
    result.size = sizeof(result);
    result.abiVersion = A5PROXY_HOOK_ABI_VERSION;
    result.functionId = A5PROXY_FUNCTION_UPDATE;
    result.signature = A5PROXY_SIGNATURE_UPDATE_CONTEXT_I32;
    result.uid = uid;
    result.pre = reinterpret_cast<A5ProxyRawHook>(pre);
    result.post = reinterpret_cast<A5ProxyRawHook>(post);
    result.userData = userData;
    return result;
}
inline FunctionInfo MakeFunctionInfo() noexcept {
    FunctionInfo info{};
    info.size = sizeof(info);
    info.abiVersion = A5PROXY_HOOK_ABI_VERSION;
    return info;
}
} // namespace Anno5Proxy::Hooks
#endif
