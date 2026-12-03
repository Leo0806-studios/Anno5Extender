#pragma once
#include "AddressLibrary/AddressTemplate.h"
namespace A5Ext::AddressLibrary::Anno2070 {

	//all functions return a pointer to the global slot. wich means if the global slot is a pointer it is T**
	namespace World::Management {
		class CGameEngine;
		class CWorldManager;
		CGameEngine*& GetGlobalCGameEngine();
		CWorldManager*& GetGlobalCWorldManager();
	}
	namespace Scripting {
		namespace Core {
			class CScriptManager;
			CScriptManager*& GetGlobalCScriptManager();
		}
		namespace CSL {
			class CKIControlEngine;
			CKIControlEngine*& GetGlobalCKIControlEngine();
		}
	}
	namespace Runtime::Application {
		class CMainControl;
		CMainControl*& GetGlobalCMainControl();
	}
	namespace Graphics::Rendering {
		class CRenderEngine;
		class CDirect3D;
		CRenderEngine*& GetGlobalCRenderEngine();
		CDirect3D*& GetGlobalCDirect3D();//is base class pointer
	}
}