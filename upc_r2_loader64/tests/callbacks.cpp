#include "HookApi.h"
#include "fixture_api.hpp"

extern "C" __declspec(dllexport) void __cdecl OwnedPre(const A5ProxyUpdateArgs* args, void*) {
    fixture::record(fixture::plugin_pre, reinterpret_cast<std::uintptr_t>(args->context));
    SetLastError(0xDEAD);
}
extern "C" __declspec(dllexport) void __cdecl OwnedPost(const A5ProxyUpdateArgs* args, std::int32_t result, void*) {
    fixture::record(fixture::plugin_post, reinterpret_cast<std::uintptr_t>(args->context),
        static_cast<std::uint32_t>(result));
    SetLastError(0xDEAD);
}
BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
