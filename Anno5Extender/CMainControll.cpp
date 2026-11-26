#include <intrin.h>
#include "../Anno5Extender/CMainControll.h"
#include <cstdint>
#include "Log.h"

// Generated bindings: validate executable/signatures before initializing.
// Compile once; do not provide competing import-library symbols.
#pragma comment(linker, "/alternatename:__imp_?FilterKey@CMainControl@Application@Runtime@Anno2070@AddressLibrary@A5Ext@@UEAA_NPEAVCKeyDef@Support@UI@456@@Z=CMainControl_filterKey")
#pragma comment(linker, "/alternatename:__imp_?FilterMouse@CMainControl@Application@Runtime@Anno2070@AddressLibrary@A5Ext@@UEAA_NPEAVDIInputPoint8@Support@UI@456@@Z=CMainControl_filterMouse")
#pragma comment(linker, "/alternatename:__imp_?ScalarDeletingDestructor@CMainControl@Application@Runtime@Anno2070@AddressLibrary@A5Ext@@UEAAPEAXI@Z=CMainControl_scalarDeletingDestructor")

extern "C" {
    A5Ext::AddressLibrary::DllEntry CMainControl_filterKey = &A5Ext::AddressLibrary::Unbound;
    A5Ext::AddressLibrary::DllEntry CMainControl_filterMouse = &A5Ext::AddressLibrary::Unbound;
    A5Ext::AddressLibrary::DllEntry CMainControl_scalarDeletingDestructor = &A5Ext::AddressLibrary::Unbound;
}

namespace A5Ext::AddressLibrary {

    template <>
    class BindingStatic<A5Ext::AddressLibrary::Anno2070::Runtime::Application::CMainControl> {
    public:
        // Deliberate compile blocker: never run a zero-RVA binding.
        static_assert(false, "Unfinished binding template: fill every zero RVA and remove this assertion, or regenerate with --rva-map.");
        BindingStatic() {
            Logger::GlobalLog("Binding A5Ext::AddressLibrary::Anno2070::Runtime::Application::CMainControlfunctions to their addresses in the executable.");
            CMainControl_filterKey = reinterpret_cast<DllEntry>(this->GetAddress(0x0)); // TODO: verified RVA
            CMainControl_filterMouse = reinterpret_cast<DllEntry>(this->GetAddress(0x0)); // TODO: verified RVA
            CMainControl_scalarDeletingDestructor = reinterpret_cast<DllEntry>(this->GetAddress(0x0)); // TODO: verified RVA
            Logger::GlobalLog("Binding A5Ext::AddressLibrary::Anno2070::Runtime::Application::CMainControlfunctions complete.");
        }

    private:
        // A specialization does not inherit the primary template helper.
        std::uintptr_t GetAddress(std::uintptr_t rva) const {
            return Module::GetInstance().GetBaseAddress() + rva;
        }
    };

    // No global instance: call explicitly AFTER executable validation.
    // Declared in the corresponding class header.
    void Initialize_CMainControlBindings() {
        static BindingStatic<A5Ext::AddressLibrary::Anno2070::Runtime::Application::CMainControl> binding;
        (void)binding;
    }

} // namespace A5Ext::AddressLibrary
