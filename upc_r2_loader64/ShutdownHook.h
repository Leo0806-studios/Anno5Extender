#pragma once

#include <Windows.h>
#include <cstdint>

namespace Anno5Proxy::Shutdown {

using Notification = DWORD(__cdecl*)() noexcept;
// Machine-level profile only: four GPR positions and raw RAX, not a recovered
// source prototype or floating-point contract. Supported native body is fixed.
using Native = std::uint64_t(__fastcall*)(std::uint64_t, std::uint64_t,
                                        std::uint64_t, std::uint64_t);

struct Status {
    bool installed{}, enabled{}, notificationClaimed{}, modulePinned{};
    std::uint32_t inFlight{};
    DWORD installStatus{ERROR_IO_PENDING}, lastNotificationStatus{ERROR_IO_PENDING};
    std::uint64_t entered{}, normalCaller{}, notifications{}, completed{};
    std::uint64_t rawReturn{};
};

// Control plane only, after successful UPC_Init and before starting plugins.
// Unsupported/changed images fail closed without patching the native target.
// Notification resides in permanently pinned code; no SDK observer scope is used.
DWORD Install(Notification notification) noexcept;

// Logical notification close only. No unhook/removal/unpin: original calls keep
// forwarding through the resident trampoline. BUSY while a detoured call remains
// in flight or an installer owns control; retry later. Zero in-flight is not an
// unload/quiescence permission. Control-plane Install/Close are serialized.
DWORD Close() noexcept;
// Individually atomic fields, not a group snapshot. Event counters saturate at
// 4096 and may undercount contention; inFlight is the separate exact call gauge.
Status ReadStatus() noexcept;

#if defined(ANNO_PROXY_SHUTDOWN_FIXTURE)
// Explicit owned-test build only, never part of shipping proxy exports. Target
// and caller RVAs are relative to the owned host EXE, whose exact disk hash and
// loaded PE/code/unwind must match. This is not arbitrary production retargeting.
struct FixtureProfile {
    std::uint32_t size{};
    std::uint32_t targetRva{}, bodySize{}, normalReturnRva{};
    std::uint32_t callerWindowRva{}, callerWindowSize{}, pdataRva{}, unwindRva{}, unwindSize{};
    const char* imageSha256{}; // Exact64 lower/upper hex, followed by NUL.
    const unsigned char* codeWithAdjacent{}; // 16 before + bodySize + 16 after.
    const unsigned char* callerWindow{};
    const unsigned char* pdataBytes{}; // Exact12-byte RUNTIME_FUNCTION.
    const unsigned char* unwindBytes{};
};
DWORD InstallFixture(Notification notification, const FixtureProfile& profile) noexcept;
#endif

} // namespace Anno5Proxy::Shutdown
