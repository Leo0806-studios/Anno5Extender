#include "Loader.h"
#include "HookRegistry.h"

#include <cstdint>

namespace {
using UpdateFunction = std::int32_t(__cdecl*)(void*);
INIT_ONCE updateOnce = INIT_ONCE_STATIC_INIT;
UpdateFunction originalUpdate = nullptr;
thread_local bool resolvingUpdate = false;
struct ResolutionScope {
    ResolutionScope() noexcept { resolvingUpdate = true; }
    ~ResolutionScope() noexcept { resolvingUpdate = false; }
};

BOOL CALLBACK ResolveUpdate(PINIT_ONCE, PVOID, PVOID*) noexcept
{
    ResolutionScope resolution;
    auto& loader = Anno5Proxy::GetLoaderState();
    if (Anno5Proxy::loadingBackend) {
        SetLastError(ERROR_POSSIBLE_DEADLOCK);
        return FALSE;
    }
    if (!InitOnceExecuteOnce(&loader.backendOnce, Anno5Proxy::PrepareBackend,
            nullptr, nullptr)) return FALSE;
    if (loader.backendStatus != ERROR_SUCCESS || !loader.backendModule) {
        SetLastError(loader.backendStatus != ERROR_SUCCESS
            ? loader.backendStatus : ERROR_INVALID_HANDLE);
        return FALSE;
    }
    originalUpdate = reinterpret_cast<UpdateFunction>(
        GetProcAddress(loader.backendModule, "UPC_Update"));
    return originalUpdate != nullptr;
}
}

// Reviewed Windows x64 game-facing contract. No SDK buffer/callback decoding.
// This is deliberately separate from UPC_Init's dedicated bootstrap path.
extern "C" std::int32_t __cdecl Proxy_UPC_Update(void* context)
{
    const DWORD incomingError = GetLastError();
    // Reject same-thread resolver/loader reentry before waiting on updateOnce.
    if (resolvingUpdate || Anno5Proxy::loadingBackend)
        Anno5Proxy::FatalBackend(ERROR_POSSIBLE_DEADLOCK);
    if (!InitOnceExecuteOnce(&updateOnce, ResolveUpdate, nullptr, nullptr))
        Anno5Proxy::FatalBackend(GetLastError());

    Anno5Proxy::Hooks::CallSnapshot hooks;
    const Anno5Proxy::Hooks::UpdateArgs args{context};
    SetLastError(incomingError);
    hooks.InvokePre(args);
    SetLastError(incomingError);

    // Exactly one original call. Original C++ exceptions propagate unchanged;
    // snapshot destruction releases leases and preserves LastError on unwind.
    const std::int32_t result = originalUpdate(context);
    const DWORD outgoingError = GetLastError();
    hooks.InvokePost(args, result);
    SetLastError(outgoingError);
    return result;
}
