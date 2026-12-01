# UPC proxy and typed observers

This x64 proxy retains the original UPC export names and ordinals. `UPC_Init`
(ordinal31) keeps its dedicated startup path: prepare and hash-check the original
backend, forward its arguments/result/LastError, then start Anno5Extender only
after result zero. This registry does not admit Init observers.

`UPC_Update` (ordinal97) is the first generic typed observer profile. The other
99 UPC exports continue forwarding to `upc_r2_loader64_anno_original` unchanged.
The three additional named exports are:

| Export | Ordinal | Purpose |
| --- | --- | --- |
| `A5Proxy_RegisterHook` | 102 | Register a typed pre/post observer pair under a function ID and GUID |
| `A5Proxy_UnregisterHook` | 103 | Retire that registration and, when safe, finish releasing its references |
| `A5Proxy_GetFunctionInfo` | 104 | Query names/capabilities/signatures without invoking the SDK |

Function IDs use the retained UPC export ordinals. Metadata for IDs1–101 is
available; metadata presence does not make a signature known or a function
observable. Update currently reports `OBSERVABLE` and signature
`UPDATE_CONTEXT_I32`; Init reports `LIFECYCLE_SPECIAL`. Registering Init or an
unreviewed function returns `ERROR_NOT_SUPPORTED`. `UPC_Uninit` remains a
forwarder; no generic shutdown or callback-drain contract is implied.

## Runtime build configuration

Use **Release** for runtime deployment and for every plugin that accesses game
objects through the address library. The game's release STL layouts differ from
Debug STL layouts. Debug fixtures here use owned fake objects only; they do not
validate Debug access to game objects. The hook API itself crosses DLL boundaries
using fixed-layout C POD records and caller-owned opaque data, not STL containers.

## Registering an Update observer

Include `HookApi.h`. The C ABI is versioned POD; the C++ helpers fill its size,
version and signature tag. Resolve the exported function types from the verified,
already loaded proxy, or link the proxy's import library. Do not initialize the
SDK again or register from DllMain.

```cpp
#include "HookApi.h"
#include <atomic>
struct Counters { std::atomic<unsigned> before{}, after{}; };

void __cdecl BeforeUpdate(const A5ProxyUpdateArgs* args, void* user) {
    // args->context is borrowed. Do not retain or dereference it here.
    static_cast<Counters*>(user)->before.fetch_add(1, std::memory_order_relaxed);
}
void __cdecl AfterUpdate(const A5ProxyUpdateArgs*, int32_t result, void* user) {
    // Observe the native 32-bit result; zero is not remote/gameplay success.
    static_cast<Counters*>(user)->after.fetch_add(1, std::memory_order_relaxed);
}

GUID id{0x3D09A572,0x138F,0x4F38,{0xBA,0x59,0xE0,0x45,0xA5,0x11,0x20,0x70}};
Counters counters; // Keep alive through final successful unregister.
auto registration = Anno5Proxy::Hooks::MakeUpdateRegistration(
    id, BeforeUpdate, AfterUpdate, &counters);
// Call your resolved A5ProxyRegisterHookFunction with &registration.
```

The API does not serialize plugin callbacks; keep their work short and use
atomics or another appropriate synchronization mechanism. Callbacks are observers: argument and
result changes are not supported. Registration needs at least one callback.
Use the exact typed callback signature corresponding to the function's reported
signature; a code address being executable does not prove its C++ signature.

The registry copies the registration, admits at most32 records per function,
and keeps GUID uniqueness within that function, including retiring records.
Pre and post callbacks run in registration sequence order. A whole-call snapshot
is taken before pre callbacks; a registration added by another thread during a
call starts observing subsequent calls. A logically removed registration still
receives the paired post callback for a normal call already in its snapshot.

Callback C++ exceptions are contained and do not replace the native result.
Original Update C++ exceptions propagate, and post observers are skipped on
that path. Original arguments, all32 result bits and incoming/outgoing LastError
are preserved. Nested Update still forwards to the original, but its observers
are suppressed to prevent observer recursion. No SEH/fault recovery, callback
deadline, full external SDK header, thread affinity or remote-success contract
is established by these mechanisms.

The Update wrapper's translation unit uses `/EHs` so MSVC emits cleanup for a
throwing original call instead of applying the `/EHsc` C-call assumption. The
owned original-exception test checks both exception propagation and snapshot
release; catching the exception alone would miss a leaked registration lease.
Init keeps its existing exception/startup behavior.

## Removing observers and module lifetime

Register on your control path, outside DllMain and SDK/pre/post callbacks.
SDK/pre/post call scopes return `ERROR_BUSY`. The DllMain prohibition is a caller
contract: this API does not detect the loader lock. A duplicate GUID
returns `ERROR_ALREADY_EXISTS`; reaching the fixed per-function capacity returns
`ERROR_NO_SYSTEM_RESOURCES`. Invalid size/signature/callback fields return
explicit Win32 errors; the three API functions preserve caller LastError.

Unregister logically removes the record from future snapshots immediately.
If calls still hold it, or removal is attempted inside SDK/pre/post execution,
it returns `ERROR_BUSY`. Keep the plugin's module reference and its userData
alive, then retry outside those scopes. **Only final `ERROR_SUCCESS` permits
freeing userData or releasing the caller's module reference.** An
`ERROR_NOT_FOUND` result is not a substitute for a pending final success.
Serialize control operations for the same function/GUID and do not reuse that
GUID until removal finishes; the external ABI has no registration-generation
token.

The registry keeps independent module references for its callbacks and releases
them only on safe control paths. It does not own userData, stop native SDK work,
join arbitrary callbacks or establish global game quiescence. Long-lived
plugins must arrange their own shutdown ordering. Do not unload the proxy or
backend while their code can still execute.

## Adding another verified function

The registry already separates UUIDs, ordering and leases by function ID. To add
a profile, recover its calling/ownership contract, add its POD arguments and
typed callback helpers/signature tag in `HookApi.h`, enable that capability and
typed dispatch in `HookRegistry.cpp`, and add its forwarding wrapper and export
mapping. Keep its original ordinal and remove only its old forwarding pragma.
Extend the owned backend and fixtures for that signature before enabling it.
Unknown signatures remain forwarders and reject observer registration.

Lifecycle entry points stay separate. Init must be able to register plugins
outside an SDK observer scope; a future shutdown entry must likewise permit
control-plane observer retirement. Suppressing nested observer calls does not
establish that the underlying SDK supports recursive calls.

## Guarded normal-exit shutdown

This change adds a guarded native hook before `ReleaseApplicationSubsystems`
at game RVA `0x57CAE0`, with notification restricted to the normal RunMainLoop
call returning to `0x135B86`. It is installed after successful existing UPC_Init
and before core/plugin initialization. The complete supported image hash,
native body and adjacent bytes, caller instruction window, PE exception entry
and unwind bytes must match. Unsupported or modified code fails closed. The
hook forwards four raw64 GPR positions and raw RAX; these machine observations
are not a recovered semantic C++ receiver/bool/return declaration.

The notification requests the existing `Anno5Extender_Shutdown` export from the
retained core handle **before** the original native release runs. It is a
normal-exit caller-only seam: it does not cover every initialization failure,
abrupt termination or other exit route. Native worker stop/wait code precedes
this call, but ignored wait results, foreign SDK threads and earlier session
retirement prevent a universal native-object or safe-unload guarantee.

An admitted shutdown request permanently closes new observer registration and
admission, and drains active Update wrapper scopes before requesting core
shutdown. It does this even when the core is absent or was never initialized;
that case closes the registry successfully without invoking a missing core.
Late bootstrap cannot reopen a shutdown request. SDK-scope/reentrant requests
return Busy. A drain timeout is retryable after calls leave; the startup gate
remains closed. Once the core export is attempted, its missing/failure/Busy result
is retained without calling it repeatedly. Current core/plugin cleanup can still
be partial after plugin failure, and it does not provide a general foreign
callback or worker drain.

Logical hook Close disables notifications and reports Busy for in-flight native
calls. It does not unhook, unpin code or stop original forwarding. No core shutdown
is invoked by DllMain or the `UPC_Uninit` forwarder. DllMain/loader-lock use of
control APIs remains prohibited by caller contract, not runtime lock detection.
The platform engine calls ContextFree before Uninit on the reviewed path; Uninit
would be too late to supply this earlier normal-exit boundary.

Build/deploy the proxy in **Release** for this integration. The existing
production core `Anno5Extender.dll` stays on the user's Debug build; this change
does not rebuild or replace that core or the original Ubisoft loader. Owned
test fixtures use their own fake core/backend DLLs and do not execute either
production module. Exact native/ABI evidence is retained under
`tests/artifacts/shutdown-research/` and `tests/artifacts/shutdown-validation/`.

## Owned validation

Run from this project directory, supplying your installed MSBuild path:

```powershell
python -B tests/verify.py --msbuild F:/VSS/MSBuild/Current/Bin/MSBuild.exe --configuration Release --shutdown
```

For static export checking only:

```powershell
python -B tests/verify.py --binary path/to/upc_r2_loader64.dll
```

The runner builds an owned backend, extender, callback DLL and executable. An
explicit `AnnoProxyFixtureBuild=true` plus `AnnoProxyFixtureBackendHash=<hash>`
property enables the isolated fake backend hash; normal builds retain the
production hash and do not use this override. Outputs, temporary files, case
copies, build logs and receipts stay under `tests/artifacts/`. Existing fixture
sources from before this change are preserved there separately. It never loads
the real Ubisoft DLL, starts Anno, deploys files, sends requests or changes the
production hash/header.

The scenarios cover exports/ordinals, unchanged Init startup, typed argument and
result forwarding, LastError, phase/registration order, stale/duplicate GUIDs,
capacity, in-flight retirement, callback module leases, registration during a
snapshot, reentry, callback exception containment, original exception forwarding,
concurrency and fail-fast backend rejection/reentry. One owned adversarial module
test drops its initial DLL reference to verify the registry's independent lease;
production plugins must still follow the conservative removal contract above.
The receipt for each run is authoritative; fixture success is not live SDK or
game-performance validation.

Earlier validation checkpoint 2026-11-30: the same 28 Update API scenarios passed
in both Debug and Release (**56 scenario runs**), with all101 UPC names/ordinals retained,
99 exact forwarders, Init/Update local, and only the three named hook API exports
added. The passing receipts are
`tests/artifacts/owned-20261130-183038-7000/receipt.json` and
`tests/artifacts/owned-release-20261130-183402-46460/receipt.json`.
The Release receipt also records exact source snapshots/hashes and unchanged
inputs through compilation and execution. The failed original-exception run and
the targeted old/new unwind comparison remain preserved separately; the assertion
was kept and the compiler cleanup issue was corrected before these passing runs.

Current shutdown validation checkpoint 2026-11-30: all **60 Release scenarios**
passed in `tests/artifacts/owned-release-20261130-191844-18532/receipt.json`: 30
proxy/API scenarios and 30 owned native-hook/core-lifecycle scenarios. This
includes actual MinHook forwarding in the owned host, caller/image/code/unwind
guard rejection, raw arguments/result and LastError, original exception cleanup,
logical close and module pinning, notification ordering/once/reentry, missing or
failing core shutdown, active-wrapper drain/timeout, and closed admission even
without an initialized core. The receipt records all 42 source hashes and asserts
unchanged source inputs. It confirms no real game/SDK access, deployment, or
production fixture exports; live normal-exit behavior remains a separate pilot.
