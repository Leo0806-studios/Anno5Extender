#include <intrin.h>
#include "../Anno5Extender/include/A5Ext/AddressLibrary/Anno2070/Runtime/Application/CGameApp.h"
#include <cstdint>
#include "Log.h"

// Generated bindings: validate executable/signatures before initializing.
// Compile once; do not provide competing import-library symbols.
#pragma comment(linker, "/alternatename:__imp_?InitFileSystem@CGameApp@Application@Runtime@Anno2070@AddressLibrary@A5Ext@@QEAA_NXZ=CGameApp_initFileSystem")
#pragma comment(linker, "/alternatename:__imp_?InitInstance@CGameApp@Application@Runtime@Anno2070@AddressLibrary@A5Ext@@UEAAXXZ=CGameApp_initInstance")
#pragma comment(linker, "/alternatename:__imp_?RunMainLoop@CGameApp@Application@Runtime@Anno2070@AddressLibrary@A5Ext@@UEAAXXZ=CGameApp_runMainLoop")

extern "C" {
    A5Ext::AddressLibrary::DllEntry CGameApp_initFileSystem = &A5Ext::AddressLibrary::Unbound;
    A5Ext::AddressLibrary::DllEntry CGameApp_initInstance = &A5Ext::AddressLibrary::Unbound;
    A5Ext::AddressLibrary::DllEntry CGameApp_runMainLoop = &A5Ext::AddressLibrary::Unbound;
}

// Raw addresses for member-key lookup resolve during static initialization.
// Module::GetInstance() must be usable then; this is not executable validation.
A5Ext::AddressLibrary::AddressTemplate<0x0, A5Ext::AddressLibrary::DllEntry> CGameApp_initFileSystem_address;
A5Ext::AddressLibrary::AddressTemplate<0x0, A5Ext::AddressLibrary::DllEntry> CGameApp_initInstance_address;
A5Ext::AddressLibrary::AddressTemplate<0x0, A5Ext::AddressLibrary::DllEntry> CGameApp_runMainLoop_address;

template <>
A5Ext::AddressLibrary::DllEntry A5Ext::AddressLibrary::ValueSmuggler<&::A5Ext::AddressLibrary::Anno2070::Runtime::Application::CGameApp::InitFileSystem, A5Ext::AddressLibrary::DllEntry>::value = CGameApp_initFileSystem_address.Get();
template <>
A5Ext::AddressLibrary::DllEntry A5Ext::AddressLibrary::ValueSmuggler<&::A5Ext::AddressLibrary::Anno2070::Runtime::Application::CGameApp::InitInstance, A5Ext::AddressLibrary::DllEntry>::value = CGameApp_initInstance_address.Get();
template <>
A5Ext::AddressLibrary::DllEntry A5Ext::AddressLibrary::ValueSmuggler<&::A5Ext::AddressLibrary::Anno2070::Runtime::Application::CGameApp::RunMainLoop, A5Ext::AddressLibrary::DllEntry>::value = CGameApp_runMainLoop_address.Get();

namespace A5Ext::AddressLibrary {

template <>
class BindingStatic<A5Ext::AddressLibrary::Anno2070::Runtime::Application::CGameApp> {
public:
    // Deliberate compile blocker: never run a zero-RVA binding.
    static_assert(false, "Unfinished binding template: fill every zero RVA and remove this assertion, or regenerate with --rva-map.");
    BindingStatic() {
        Logger::GlobalLog("Binding A5Ext::AddressLibrary::Anno2070::Runtime::Application::CGameApp functions to their addresses in the executable.");
        CGameApp_initFileSystem = CGameApp_initFileSystem_address.Get(); // TODO: verified RVA above
        CGameApp_initInstance = CGameApp_initInstance_address.Get(); // TODO: verified RVA above
        CGameApp_runMainLoop = CGameApp_runMainLoop_address.Get(); // TODO: verified RVA above
        Logger::GlobalLog("Binding A5Ext::AddressLibrary::Anno2070::Runtime::Application::CGameApp functions complete.");
    }
};

// No global instance: call explicitly AFTER executable validation.
// Declared in the corresponding class header.
void Initialize_CGameAppBindings() {
    static BindingStatic<A5Ext::AddressLibrary::Anno2070::Runtime::Application::CGameApp> binding;
    (void)binding;
}

} // namespace A5Ext::AddressLibrary
