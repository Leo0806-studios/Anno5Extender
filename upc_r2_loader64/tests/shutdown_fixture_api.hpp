#pragma once
#include "ShutdownHook.h"
#include "HookApi.h"
#include <cstdint>

namespace shutdown_fixture {
inline constexpr std::uint32_t profile_magic=0x53483541;
#pragma pack(push,1)
struct FileProfile {
    std::uint32_t magic,targetRva,bodySize,normalReturnRva,callerWindowRva,
        callerWindowSize,pdataRva,unwindRva,unwindSize;
    char imageHash[65];
};
#pragma pack(pop)
struct LoaderStatus { std::uint32_t phase; DWORD result; bool invoked,finished,initialized; };
using Install=DWORD(__cdecl*)(Anno5Proxy::Shutdown::Notification,const Anno5Proxy::Shutdown::FixtureProfile*);
using Control=DWORD(__cdecl*)();
using Read=void(__cdecl*)(Anno5Proxy::Shutdown::Status*);
using Configure=void(__cdecl*)(HMODULE,std::uint32_t);
using ReadLoader=void(__cdecl*)(LoaderStatus*);
using Hold=DWORD(__cdecl*)(HANDLE,HANDLE);
}
