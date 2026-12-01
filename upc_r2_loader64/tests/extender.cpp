#include <Windows.h>
#include <atomic>
#include <cstring>
#include <cstdint>
#include "fixture_api.hpp"
#include "HookApi.h"
static std::atomic<unsigned> calls{};
static std::atomic<unsigned> shutdown_calls{};
static DWORD shutdown_reentry=ERROR_IO_PENDING;
static DWORD late_status=ERROR_NOT_READY;
static void __cdecl LatePre(const A5ProxyUpdateArgs* args,void*) {
    fixture::record(fixture::plugin_pre,reinterpret_cast<std::uintptr_t>(args->context));
}
static void __cdecl LatePost(const A5ProxyUpdateArgs* args,std::int32_t result,void*) {
    fixture::record(fixture::plugin_post,reinterpret_cast<std::uintptr_t>(args->context),static_cast<std::uint32_t>(result));
}
static DWORD WINAPI Reenter(void*)
{
    using Init = int(__cdecl*)(std::uint32_t, std::uint32_t);
    auto init = reinterpret_cast<Init>(GetProcAddress(GetModuleHandleW(L"upc_r2_loader64.dll"), "UPC_Init"));
    SetLastError(fixture::incoming_error);
    const auto result = init(3, 4);
    return result == 0 && GetLastError() == fixture::outgoing_error ? 0 : 1003;
}
extern "C" __declspec(dllexport) DWORD __cdecl Anno5Extender_Init() noexcept
{
    ++calls;
    fixture::record(fixture::extender_init);
    char mode[64]{};
    GetEnvironmentVariableA("ANNO_FIXTURE_MODE", mode, sizeof(mode));
    if (!strcmp(mode,"startup-late-register")) {
        const auto add=reinterpret_cast<A5ProxyRegisterHookFunction>(GetProcAddress(GetModuleHandleW(L"upc_r2_loader64.dll"),"A5Proxy_RegisterHook"));
        const auto reg=Anno5Proxy::Hooks::MakeUpdateRegistration(fixture::late_uid,LatePre,LatePost);
        late_status=add?add(&reg):ERROR_PROC_NOT_FOUND;
    }
    if (!strcmp(mode, "startup-concurrent")) Sleep(150);
    if (!strcmp(mode, "startup-reentrant")) {
        HANDLE worker = CreateThread(nullptr, 0, Reenter, nullptr, 0, nullptr);
        if (!worker) return 1001;
        DWORD wait = WaitForSingleObject(worker, 5000);
        CloseHandle(worker);
        if (wait != WAIT_OBJECT_0) return 1002;
    }
    return !strcmp(mode, "startup-failed") ? ERROR_ACCESS_DENIED : ERROR_SUCCESS;
}
extern "C" __declspec(dllexport) unsigned FixtureCalls() { return calls.load(); }
extern "C" __declspec(dllexport) DWORD FixtureLateStatus() { return late_status; }
#if !defined(ANNO_FIXTURE_NO_SHUTDOWN)
extern "C" __declspec(dllexport) DWORD __cdecl Anno5Extender_Shutdown() noexcept {
    ++shutdown_calls;
    fixture::record(fixture::extender_shutdown);
    char mode[80]{};GetEnvironmentVariableA("ANNO_FIXTURE_MODE",mode,sizeof(mode));
    if (!strcmp(mode,"core-reentry")) {
        using Reenter=DWORD(__cdecl*)();
        const auto reenter=reinterpret_cast<Reenter>(GetProcAddress(GetModuleHandleW(nullptr),"FixtureShutdownReenter"));
        shutdown_reentry=reenter?reenter():ERROR_PROC_NOT_FOUND;
    }
    SetLastError(0xA5DEAD);
    if (!strcmp(mode,"core-failure"))return ERROR_ACCESS_DENIED;
    if (!strcmp(mode,"core-busy"))return ERROR_BUSY;
    return ERROR_SUCCESS;
}
#endif
extern "C" __declspec(dllexport) unsigned FixtureShutdownCalls() { return shutdown_calls.load(); }
extern "C" __declspec(dllexport) DWORD FixtureShutdownReentry() { return shutdown_reentry; }
