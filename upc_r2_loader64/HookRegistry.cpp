#include "HookRegistry.h"

#include <cstring>
#include <limits>

namespace Anno5Proxy::Hooks {
namespace {

enum class RecordState : std::uint32_t { Free, Live, Retiring };
struct Record {
    RecordState state{};
    GUID uid{};
    A5ProxyRawHook pre{}, post{};
    void* userData{};
    HMODULE preModule{}, postModule{};
    std::uint64_t order{}, inFlight{};
};
struct FunctionRow {
    Record records[A5PROXY_HOOKS_PER_FUNCTION]{};
    std::uint64_t nextOrder{1};
};
struct Registry {
    SRWLOCK lock = SRWLOCK_INIT;
    CONDITION_VARIABLE changed = CONDITION_VARIABLE_INIT;
    bool closing{};
    std::uint64_t activeCalls{};
    FunctionRow functions[101]{};
};
static_assert(sizeof(Registry) < 512 * 1024, "Bounded resident per-function registry");
constinit Registry registry{};
thread_local bool insideSdkCall = false;

struct RestoreLastError {
    DWORD value{GetLastError()};
    ~RestoreLastError() noexcept { SetLastError(value); }
};
struct ExclusiveLock {
    ExclusiveLock() noexcept { AcquireSRWLockExclusive(&registry.lock); }
    ~ExclusiveLock() noexcept { ReleaseSRWLockExclusive(&registry.lock); }
};

constexpr const char* exportNames[] = {
    nullptr,
    "UPC_AchievementImageFree",
    "UPC_AchievementImageGet",
    "UPC_AchievementListFree",
    "UPC_AchievementListGet",
    "UPC_AchievementUnlock",
    "UPC_ApplicationIdGet",
    "UPC_AvatarFree",
    "UPC_AvatarGet",
    "UPC_BlacklistAdd",
    "UPC_BlacklistHas",
    "UPC_BlacklistHas_Extended",
    "UPC_CPUScoreGet",
    "UPC_Cancel",
    "UPC_ContextCreate",
    "UPC_ContextFree",
    "UPC_EmailGet",
    "UPC_EmailGet_Extended",
    "UPC_ErrorToString",
    "UPC_EventNextPeek",
    "UPC_EventNextPoll",
    "UPC_EventRegisterHandler",
    "UPC_FriendAdd",
    "UPC_FriendCheck",
    "UPC_FriendCheck_Extended",
    "UPC_FriendListFree",
    "UPC_FriendListGet",
    "UPC_FriendRemove",
    "UPC_GPUScoreGet",
    "UPC_IdGet",
    "UPC_IdGet_Extended",
    "UPC_Init",
    "UPC_InstallChunkListFree",
    "UPC_InstallChunkListGet",
    "UPC_InstallChunksOrderUpdate",
    "UPC_InstallChunksOrderUpdate_Extended",
    "UPC_InstallChunksPresenceCheck",
    "UPC_InstallLanguageGet",
    "UPC_InstallLanguageGet_Extended",
    "UPC_LaunchApp",
    "UPC_MultiplayerInvite",
    "UPC_MultiplayerInviteAnswer",
    "UPC_MultiplayerSessionClear",
    "UPC_MultiplayerSessionClear_Extended",
    "UPC_MultiplayerSessionFree",
    "UPC_MultiplayerSessionGet",
    "UPC_MultiplayerSessionSet",
    "UPC_MultiplayerSessionSet_Extended",
    "UPC_NameGet",
    "UPC_NameGet_Extended",
    "UPC_OverlayBrowserUrlShow",
    "UPC_OverlayFriendInvitationShow",
    "UPC_OverlayFriendInvitationShow_Extended",
    "UPC_OverlayFriendSelectionFree",
    "UPC_OverlayFriendSelectionShow",
    "UPC_OverlayMicroAppShow",
    "UPC_OverlayNotificationShow",
    "UPC_OverlayNotificationShow_Extended",
    "UPC_OverlayShow",
    "UPC_ProductConsume",
    "UPC_ProductConsumeSignatureFree",
    "UPC_ProductListFree",
    "UPC_ProductListGet",
    "UPC_RichPresenceSet",
    "UPC_RichPresenceSet_Extended",
    "UPC_ShowBrowserUrl",
    "UPC_StorageFileClose",
    "UPC_StorageFileDelete",
    "UPC_StorageFileListFree",
    "UPC_StorageFileListGet",
    "UPC_StorageFileOpen",
    "UPC_StorageFileRead",
    "UPC_StorageFileWrite",
    "UPC_StoreCheckout",
    "UPC_StoreIsEnabled",
    "UPC_StoreIsEnabled_Extended",
    "UPC_StoreLanguageSet",
    "UPC_StorePartnerGet",
    "UPC_StorePartnerGet_Extended",
    "UPC_StoreProductDetailsShow",
    "UPC_StoreProductListFree",
    "UPC_StoreProductListGet",
    "UPC_StoreProductsShow",
    "UPC_StreamingCurrentUserCountryFree",
    "UPC_StreamingCurrentUserCountryGet",
    "UPC_StreamingDeviceTypeGet",
    "UPC_StreamingInputGamepadTypeGet",
    "UPC_StreamingInputTypeGet",
    "UPC_StreamingNetworkDelayForInputGet",
    "UPC_StreamingNetworkDelayForVideoGet",
    "UPC_StreamingNetworkDelayRoundtripGet",
    "UPC_StreamingResolutionFree",
    "UPC_StreamingResolutionGet",
    "UPC_StreamingTypeGet",
    "UPC_TicketGet",
    "UPC_TicketGet_Extended",
    "UPC_Uninit",
    "UPC_Update",
    "UPC_UserFree",
    "UPC_UserGet",
    "UPC_UserPlayedWithAdd",
    "UPC_UserPlayedWithAdd_Extended",
};
static_assert(sizeof(exportNames) / sizeof(exportNames[0]) == 102);
static_assert(sizeof(void*) == 8, "The proxy hook ABI is x64 only");

bool SameGuid(const GUID& a, const GUID& b) noexcept {
    return std::memcmp(&a, &b, sizeof(GUID)) == 0;
}
bool EmptyGuid(const GUID& value) noexcept {
    constexpr GUID empty{};
    return SameGuid(value, empty);
}
bool KnownFunction(std::uint32_t id) noexcept { return id > 0 && id < 102; }
bool Observable(std::uint32_t id) noexcept { return id == A5PROXY_FUNCTION_UPDATE; }

DWORD AcquireCallbackModule(A5ProxyRawHook callback, HMODULE& module) noexcept {
    module = nullptr;
    if (!callback) return ERROR_SUCCESS;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(callback), &module)) {
        const DWORD status = GetLastError();
        return status ? status : ERROR_MOD_NOT_FOUND;
    }
    MEMORY_BASIC_INFORMATION page{};
    const auto bytes = VirtualQuery(reinterpret_cast<LPCVOID>(callback), &page, sizeof(page));
    const DWORD access = page.Protect & 0xFF;
    const bool executable = access == PAGE_EXECUTE || access == PAGE_EXECUTE_READ ||
        access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY;
    if (bytes != sizeof(page) || page.State != MEM_COMMIT || !executable ||
        (page.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
        FreeLibrary(module); // Registration control plane, never an SDK scope.
        module = nullptr;
        return ERROR_INVALID_ADDRESS;
    }
    // A page check is not proof of a function boundary/signature. Trusted callers
    // still provide valid typed callbacks and keep their own module reference.
    return ERROR_SUCCESS;
}
void ReleaseModules(HMODULE pre, HMODULE post) noexcept {
    // Only Register's failure path or final external Unregister calls here.
    // If addresses share a module, two AddRefs were acquired and are released.
    if (pre) FreeLibrary(pre);
    if (post) FreeLibrary(post);
}

} // namespace

bool IsInsideSdkCall() noexcept { return insideSdkCall; }

CallSnapshot::CallSnapshot(std::uint32_t functionId) noexcept : functionId_(functionId) {
    RestoreLastError preserve;
    previousInsideSdk_ = insideSdkCall;
    insideSdkCall = true;
    // Nested SDK calls still forward, but do not recursively invoke observers.
    if (!Observable(functionId_)) return;
    ExclusiveLock lock;
    ++registry.activeCalls;
    counted_ = true;
    if (previousInsideSdk_ || registry.closing) return;
    auto& row = registry.functions[functionId_ - 1];
    for (std::uint32_t index = 0; index != A5PROXY_HOOKS_PER_FUNCTION; ++index) {
        auto& record = row.records[index];
        if (record.state != RecordState::Live) continue;
        ++record.inFlight;
        auto& entry = entries_[count_++];
        entry.slot = index;
        entry.order = record.order;
        entry.pre = record.pre;
        entry.post = record.post;
        entry.userData = record.userData;
    }
    // Stable registration order even when earlier physical slots are reused.
    // Bounded insertion sort: at most32 entries, no allocation or foreign code.
    for (std::size_t i = 1; i < count_; ++i) {
        auto value = entries_[i];
        std::size_t at = i;
        while (at > 0 && entries_[at - 1].order > value.order) {
            entries_[at] = entries_[at - 1];
            --at;
        }
        entries_[at] = value;
    }
}
CallSnapshot::~CallSnapshot() noexcept {
    RestoreLastError preserve;
    if (counted_) {
        ExclusiveLock lock;
        auto& row = registry.functions[functionId_ - 1];
        for (std::size_t i = 0; i != count_; ++i) {
            auto& record = row.records[entries_[i].slot];
            --record.inFlight;
        }
        --registry.activeCalls;
        if (registry.closing && !registry.activeCalls)
            WakeAllConditionVariable(&registry.changed);
    }
    insideSdkCall = previousInsideSdk_;
    // Retiring records stay reserved; no FreeLibrary from an SDK/unwind path.
}
void CallSnapshot::InvokePre(const UpdateArgs& args) const noexcept {
    if (functionId_ != A5PROXY_FUNCTION_UPDATE) return;
    for (std::size_t i = 0; i != count_; ++i) {
        const auto& entry = entries_[i];
        if (!entry.pre) continue;
        RestoreLastError preserve;
        try { reinterpret_cast<UpdatePre>(entry.pre)(&args, entry.userData); }
        catch (...) { /* A plugin's C++ exception cannot suppress the SDK call. */ }
    }
}
void CallSnapshot::InvokePost(const UpdateArgs& args, std::int32_t result) const noexcept {
    if (functionId_ != A5PROXY_FUNCTION_UPDATE) return;
    for (std::size_t i = 0; i != count_; ++i) {
        const auto& entry = entries_[i];
        if (!entry.post) continue;
        RestoreLastError preserve;
        try { reinterpret_cast<UpdatePost>(entry.post)(&args, result, entry.userData); }
        catch (...) { /* Preserve the original result, LastError and later observers. */ }
    }
}

DWORD Register(const A5ProxyHookRegistration* input) noexcept {
    RestoreLastError preserve;
    if (insideSdkCall) return ERROR_BUSY;
    if (!input || input->size != sizeof(*input)) return ERROR_INVALID_PARAMETER;
    const auto value = *input;
    if (value.abiVersion != A5PROXY_HOOK_ABI_VERSION) return ERROR_REVISION_MISMATCH;
    if (!Observable(value.functionId)) return ERROR_NOT_SUPPORTED;
    if (value.signature != A5PROXY_SIGNATURE_UPDATE_CONTEXT_I32 ||
        EmptyGuid(value.uid) || (!value.pre && !value.post)) return ERROR_INVALID_PARAMETER;
    {
        ExclusiveLock lock;
        if (registry.closing) return ERROR_SHUTDOWN_IN_PROGRESS;
    }

    HMODULE pre = nullptr, post = nullptr;
    auto status = AcquireCallbackModule(value.pre, pre);
    if (!status) status = AcquireCallbackModule(value.post, post);
    if (status) {
        ReleaseModules(pre, post);
        return status;
    }
    {
        ExclusiveLock lock;
        auto& row = registry.functions[value.functionId - 1];
        if (registry.closing) status = ERROR_SHUTDOWN_IN_PROGRESS;
        Record* empty = nullptr;
        for (auto& record : row.records) {
            if (status) break;
            if (record.state != RecordState::Free && SameGuid(record.uid, value.uid)) {
                status = ERROR_ALREADY_EXISTS;
                break;
            }
            if (record.state == RecordState::Free && !empty) empty = &record;
        }
        if (!status) {
            if (!empty) status = ERROR_NO_SYSTEM_RESOURCES;
            else if (row.nextOrder == (std::numeric_limits<std::uint64_t>::max)())
                status = ERROR_ARITHMETIC_OVERFLOW;
            else {
                empty->uid = value.uid;
                empty->pre = value.pre;
                empty->post = value.post;
                empty->userData = value.userData;
                empty->preModule = pre;
                empty->postModule = post;
                empty->order = row.nextOrder++;
                empty->inFlight = 0;
                empty->state = RecordState::Live;
            }
        }
    }
    if (status) ReleaseModules(pre, post);
    return status;
}

DWORD Unregister(std::uint32_t functionId, const GUID* uid) noexcept {
    RestoreLastError preserve;
    if (!Observable(functionId)) return ERROR_NOT_SUPPORTED;
    if (!uid || EmptyGuid(*uid)) return ERROR_INVALID_PARAMETER;
    HMODULE pre = nullptr, post = nullptr;
    bool found = false;
    {
        ExclusiveLock lock;
        auto& row = registry.functions[functionId - 1];
        for (auto& record : row.records) {
            if (record.state == RecordState::Free || !SameGuid(record.uid, *uid)) continue;
            found = true;
            record.state = RecordState::Retiring;
            if (record.inFlight || insideSdkCall) return ERROR_BUSY;
            pre = record.preModule;
            post = record.postModule;
            record = Record{};
            break;
        }
    }
    if (!found) return ERROR_NOT_FOUND;
    ReleaseModules(pre, post);
    return ERROR_SUCCESS;
}

DWORD GetFunctionInfo(std::uint32_t functionId, A5ProxyHookFunctionInfo* info) noexcept {
    RestoreLastError preserve;
    if (!info || info->size != sizeof(*info)) return ERROR_INVALID_PARAMETER;
    if (info->abiVersion != A5PROXY_HOOK_ABI_VERSION) return ERROR_REVISION_MISMATCH;
    if (!KnownFunction(functionId)) return ERROR_NOT_FOUND;
    A5ProxyHookFunctionInfo value{};
    value.size = sizeof(value);
    value.abiVersion = A5PROXY_HOOK_ABI_VERSION;
    value.functionId = functionId;
    if (functionId == A5PROXY_FUNCTION_INIT) value.capabilities = A5PROXY_CAP_LIFECYCLE_SPECIAL;
    if (Observable(functionId)) {
        value.signature = A5PROXY_SIGNATURE_UPDATE_CONTEXT_I32;
        value.capabilities = A5PROXY_CAP_OBSERVABLE;
        value.capacity = A5PROXY_HOOKS_PER_FUNCTION;
        ExclusiveLock lock;
        if (registry.closing) value.capabilities |= A5PROXY_CAP_DRAINING;
        const auto& row = registry.functions[functionId - 1];
        for (const auto& record : row.records) {
            if (record.state == RecordState::Live) ++value.activeRegistrations;
            if (record.state == RecordState::Retiring) ++value.retiringRegistrations;
        }
    }
    const auto* name = exportNames[functionId];
    for (std::size_t i = 0; name[i] && i + 1 < sizeof(value.name); ++i) value.name[i] = name[i];
    *info = value;
    return ERROR_SUCCESS;
}

DWORD BeginShutdown(DWORD timeoutMilliseconds) noexcept {
    RestoreLastError preserve;
    if (insideSdkCall) return ERROR_BUSY;
    const ULONGLONG started = GetTickCount64();
    ExclusiveLock lock;
    registry.closing = true;
    for (auto& row : registry.functions)
        for (auto& record : row.records)
            if (record.state == RecordState::Live) record.state = RecordState::Retiring;
    while (registry.activeCalls) {
        DWORD remaining = INFINITE;
        if (timeoutMilliseconds != INFINITE) {
            const auto elapsed = GetTickCount64() - started;
            if (elapsed >= timeoutMilliseconds) return ERROR_BUSY;
            remaining = timeoutMilliseconds - static_cast<DWORD>(elapsed);
        }
        if (!SleepConditionVariableSRW(&registry.changed, &registry.lock, remaining, 0)) {
            const DWORD error = GetLastError();
            return error == ERROR_TIMEOUT ? ERROR_BUSY : error;
        }
    }
    return ERROR_SUCCESS;
}

DWORD FinishShutdown() noexcept {
    RestoreLastError preserve;
    if (insideSdkCall) return ERROR_BUSY;
    {
        ExclusiveLock lock;
        if (!registry.closing) return ERROR_INVALID_STATE;
        for (const auto& row : registry.functions)
            for (const auto& record : row.records)
                if (record.inFlight) return ERROR_BUSY;
    }
    for (auto& row : registry.functions) {
        HMODULE modules[A5PROXY_HOOKS_PER_FUNCTION * 2]{};
        std::size_t count = 0;
        {
            ExclusiveLock lock;
            for (auto& record : row.records) {
                if (record.state == RecordState::Free) continue;
                if (record.preModule) modules[count++] = record.preModule;
                if (record.postModule) modules[count++] = record.postModule;
                record = Record{};
            }
        }
        for (std::size_t i = 0; i != count; ++i) FreeLibrary(modules[i]);
    }
    return ERROR_SUCCESS;
}

} // namespace Anno5Proxy::Hooks

extern "C" DWORD __cdecl A5Proxy_RegisterHook(const A5ProxyHookRegistration* registration) {
    return Anno5Proxy::Hooks::Register(registration);
}
extern "C" DWORD __cdecl A5Proxy_UnregisterHook(uint32_t functionId, const GUID* uid) {
    return Anno5Proxy::Hooks::Unregister(functionId, uid);
}
extern "C" DWORD __cdecl A5Proxy_GetFunctionInfo(uint32_t functionId, A5ProxyHookFunctionInfo* info) {
    return Anno5Proxy::Hooks::GetFunctionInfo(functionId, info);
}
