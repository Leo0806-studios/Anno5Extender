#pragma once
#include <Windows.h>
#include <cstdint>

namespace fixture {
inline constexpr std::uint32_t incoming_error = 0x4321;
inline constexpr std::uint32_t outgoing_error = 0x8765;
inline constexpr std::uint64_t context_magic = 0xF178A5E0C0FFEE11ULL;
enum Event : unsigned { backend_init = 1, backend_update = 2, extender_init = 3,
    extender_shutdown = 4, native_original = 5, native_notification = 6, backend_uninit = 7,
    pre_a = 10, post_a = 11, pre_b = 12, post_b = 13, plugin_pre = 14, plugin_post = 15 };
inline constexpr GUID late_uid{0xA520F17E,0x51A7,0x40A5,{0x8A,0x73,0x11,0x22,0x33,0x44,0x55,0x66}};
struct Context {
    std::uint64_t magic{context_magic};
    std::int32_t result{};
    bool throw_original{};
    HANDLE entered{}, release{};
};
struct OriginalException { std::uint64_t marker; };
using Record = void(__cdecl*)(unsigned event, std::uint64_t a, std::uint64_t b);
inline void record(unsigned event, std::uint64_t a = 0, std::uint64_t b = 0) {
    const auto sink = reinterpret_cast<Record>(GetProcAddress(GetModuleHandleW(nullptr), "FixtureRecord"));
    if (sink) sink(event, a, b);
}
}
