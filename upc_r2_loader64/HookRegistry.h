#pragma once

#include "HookApi.h"
#include <cstddef>
#include <cstdint>

namespace Anno5Proxy::Hooks {

// Internal, resident whole-call lease. Construct before pre/original/post; keep
// alive through original SDK execution, including unwind. Destructor never
// releases module references or invokes foreign code. Original exceptions are
// not caught here; root wrapper invokes post only after a normal original return.
// This scope also prevents control-plane module releases from SDK/pre/post code.
class CallSnapshot final {
public:
    explicit CallSnapshot(std::uint32_t functionId = A5PROXY_FUNCTION_UPDATE) noexcept;
    ~CallSnapshot() noexcept;
    CallSnapshot(const CallSnapshot&) = delete;
    CallSnapshot& operator=(const CallSnapshot&) = delete;

    void InvokePre(const UpdateArgs& args) const noexcept;
    void InvokePost(const UpdateArgs& args, std::int32_t result) const noexcept;
    std::size_t Count() const noexcept { return count_; }

private:
    struct Entry {
        std::uint32_t slot{};
        std::uint64_t order{};
        A5ProxyRawHook pre{}, post{};
        void* userData{};
    };
    Entry entries_[A5PROXY_HOOKS_PER_FUNCTION]{};
    std::size_t count_{};
    std::uint32_t functionId_{};
    bool previousInsideSdk_{};
    bool counted_{};
};

// Internal lifecycle predicate; no ownership or SDK readiness is implied.
bool IsInsideSdkCall() noexcept;

// Dedicated lifecycle control; never call from an SDK/pre/post callback.
// Original SDK calls continue forwarding. This is not SDK-wide quiescence.
DWORD BeginShutdown(DWORD timeoutMilliseconds) noexcept;
DWORD FinishShutdown() noexcept;

} // namespace Anno5Proxy::Hooks
