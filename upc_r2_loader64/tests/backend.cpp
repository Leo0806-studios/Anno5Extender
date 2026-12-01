#include <Windows.h>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "fixture_api.hpp"
static std::atomic<unsigned> calls{}, bad_error{};
extern "C" int __cdecl FixtureUpcInit(std::uint32_t a, std::uint32_t b)
{
    if (GetLastError() != fixture::incoming_error) ++bad_error;
    ++calls;
    fixture::record(fixture::backend_init, a, b);
    char value[32]{};
    GetEnvironmentVariableA("ANNO_FIXTURE_INIT_RESULT", value, sizeof(value));
    const auto result = static_cast<std::int32_t>(std::strtoul(value, nullptr, 0));
    SetLastError(fixture::outgoing_error);
    return result;
}
extern "C" std::int32_t __cdecl FixtureUpcUpdate(void* opaque)
{
    if (GetLastError() != fixture::incoming_error) ++bad_error;
    ++calls;
    auto* context = static_cast<fixture::Context*>(opaque);
    if (!context || context->magic != fixture::context_magic) {
        ++bad_error;
        SetLastError(fixture::outgoing_error);
        return static_cast<std::int32_t>(0xC0FFEE00U);
    }
    fixture::record(fixture::backend_update, reinterpret_cast<std::uintptr_t>(opaque),
        static_cast<std::uint32_t>(context->result));
    if (context->entered) SetEvent(context->entered);
    if (context->release && WaitForSingleObject(context->release, 10000) != WAIT_OBJECT_0)
        throw fixture::OriginalException{0xBADB10C};
    SetLastError(fixture::outgoing_error);
    if (context->throw_original) throw fixture::OriginalException{0xF17ECA11};
    return context->result;
}
extern "C" std::uint64_t __cdecl FixtureForward(std::uint64_t a, std::uint64_t b, std::uint64_t c, std::uint64_t d)
{
    return a ^ b ^ c ^ d;
}
extern "C" void __cdecl FixtureUpcUninit() { fixture::record(fixture::backend_uninit); }
extern "C" __declspec(dllexport) unsigned FixtureCalls() { return calls.load(); }
extern "C" __declspec(dllexport) unsigned FixtureBadError() { return bad_error.load(); }
BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        char mode[64]{};
        GetEnvironmentVariableA("ANNO_FIXTURE_MODE", mode, sizeof(mode));
        if (!std::strcmp(mode,"backend-reentry")) {
            using Update = std::int32_t(__cdecl*)(void*);
            const auto update = reinterpret_cast<Update>(GetProcAddress(GetModuleHandleW(L"upc_r2_loader64.dll"),"UPC_Update"));
            if (update) update(nullptr); // Owned failure-path fixture, never real SDK code.
        }
    }
    return TRUE;
}
