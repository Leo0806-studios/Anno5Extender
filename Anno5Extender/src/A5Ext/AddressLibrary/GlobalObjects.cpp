#include "AddressLibrary/AddressTemplate.h"
#include "AddressLibrary/Anno2070/GlobalObjects.h"

namespace A5Ext::AddressLibrary::Anno2070 {
    

	
World::Management::CGameEngine*& World::Management::GetGlobalCGameEngine()
{
	return AddressTemplate<0x1ba1428, World::Management::CGameEngine *>::Get();
}

World::Management::CWorldManager*& World::Management::GetGlobalCWorldManager()
{
	return AddressTemplate< 0x1ba1590, World::Management::CWorldManager*>::Get();
}

Scripting::Core::CScriptManager*& Scripting::Core::GetGlobalCScriptManager()
{
	return AddressTemplate< 0x1ba2a98, Scripting::Core::CScriptManager*>::Get();
}

Scripting::CSL::CKIControlEngine*& Scripting::CSL::GetGlobalCKIControlEngine()
{
	return AddressTemplate< 0x1ba1508, Scripting::CSL::CKIControlEngine*>::Get();
}

Runtime::Application::CMainControl*& Runtime::Application::GetGlobalCMainControl()
{
	return AddressTemplate< 0x1ba1510, Runtime::Application::CMainControl*>::Get();
}

Graphics::Rendering::CRenderEngine*& Graphics::Rendering::GetGlobalCRenderEngine()
{
	return AddressTemplate< 0x1ba25e0, Graphics::Rendering::CRenderEngine*>::Get();
}

Graphics::Rendering::CDirect3D*& Graphics::Rendering::GetGlobalCDirect3D()
{
	return AddressTemplate< 0x1ba25e8, Graphics::Rendering::CDirect3D*>::Get();
}

}