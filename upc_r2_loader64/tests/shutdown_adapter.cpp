// Owned fixture adapter only. This DLL is never installed or used as a UPC DLL.
#include "shutdown_fixture_api.hpp"
#include "Loader.h"
#include "HookRegistry.h"
#include <cwchar>

extern "C" __declspec(dllexport) DWORD __cdecl OwnedInstall(
    Anno5Proxy::Shutdown::Notification notify,const Anno5Proxy::Shutdown::FixtureProfile* profile) {
    return profile?Anno5Proxy::Shutdown::InstallFixture(notify,*profile):ERROR_INVALID_PARAMETER;
}
extern "C" __declspec(dllexport) DWORD __cdecl OwnedClose() { return Anno5Proxy::Shutdown::Close(); }
extern "C" __declspec(dllexport) void __cdecl OwnedRead(Anno5Proxy::Shutdown::Status* output) {
    if(output)*output=Anno5Proxy::Shutdown::ReadStatus();
}
extern "C" __declspec(dllexport) void __cdecl OwnedConfigureCore(HMODULE core,std::uint32_t flags) {
    auto& state=Anno5Proxy::GetLoaderState();state.extenderModule=core;
    state.coreInitInvoked.store((flags&1)!=0);
    state.coreInitFinished.store((flags&2)!=0);
    state.extenderInitialized.store((flags&4)!=0);
    state.coreStartPhase.store((flags&1)?((flags&2)?2U:1U):0U);
}
extern "C" __declspec(dllexport) DWORD __cdecl OwnedRunShutdown() { return Anno5Proxy::RunExtenderShutdown(); }
extern "C" __declspec(dllexport) DWORD __cdecl OwnedRunInsideSdk() {
    Anno5Proxy::Hooks::CallSnapshot scope;
    return Anno5Proxy::RunExtenderShutdown();
}
extern "C" __declspec(dllexport) void __cdecl OwnedReadLoader(shutdown_fixture::LoaderStatus* output) {
    if(!output)return;
    auto& state=Anno5Proxy::GetLoaderState();
    *output={state.shutdownPhase.load(),state.shutdownResult.load(),state.coreInitInvoked.load(),
        state.coreInitFinished.load(),state.extenderInitialized.load()};
}
extern "C" __declspec(dllexport) DWORD __cdecl OwnedHoldSnapshot(HANDLE entered,HANDLE release) {
    Anno5Proxy::Hooks::CallSnapshot scope;
    SetEvent(entered);
    return WaitForSingleObject(release,10000)==WAIT_OBJECT_0?ERROR_SUCCESS:ERROR_TIMEOUT;
}
extern "C" __declspec(dllexport) DWORD __cdecl OwnedRegister(const A5ProxyHookRegistration* registration) {
    return A5Proxy_RegisterHook(registration);
}
extern "C" __declspec(dllexport) DWORD __cdecl OwnedUnregister(std::uint32_t functionId,const GUID* uid) {
    return A5Proxy_UnregisterHook(functionId,uid);
}
extern "C" __declspec(dllexport) DWORD __cdecl OwnedGetInfo(std::uint32_t functionId,A5ProxyHookFunctionInfo* info) {
    return A5Proxy_GetFunctionInfo(functionId,info);
}
extern "C" __declspec(dllexport) void __cdecl OwnedTryStartCore(const wchar_t* path) {
    auto& state=Anno5Proxy::GetLoaderState();
    if(path)wcscpy_s(state.extenderPath,path);
    Anno5Proxy::StartExtender();
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_ATTACH)Anno5Proxy::GetLoaderState().selfModule=module;
    return TRUE;
}
