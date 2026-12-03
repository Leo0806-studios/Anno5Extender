#pragma once
#include <map>
#include <vector>
#include <Windows.h>
#include "AddressLibrary/AddressTemplate.h"
#include "AddressLibrary/Anno2070/Core/Strings/CRDString.h"
#include "AddressLibrary/Anno2070/Core/Strings/CRDStringW.h"
#include "AddressLibrary/Anno2070/Runtime/Application/CGameApp.h"
#include "AddressLibrary/Anno2070/Runtime/Support/CDIEngineInterface.h"
namespace A5Ext::AddressLibrary::Anno2070 {
	namespace Network::mgwa {
		class CMetaGameWebAdapterImpl;
	}
	namespace Network::Social {
		class CFriendSystem;
	}
	namespace Network::Platform {
		class CAddonIntro;
		class CAddonChecker;
	}
	namespace World::Management {
		class CGameEngine;
	}
	namespace Gameplay::Triggers {
		class CTriggerEngine;
	}
	namespace Gameplay::Players {
		class CPlayerProfile;
	}
	namespace Gameplay::Items {
		class CItemManager;
	}
	namespace Gameplay::Strategy {
		class CServerPHPImplementation;
	}
	namespace Gameplay::Quests::Core {
		class CDailyQuestManager;
	}
	namespace Diagnostics {
		class CTimeKeeperDebugOutput;
		class CGameInfoDebugOutput;
		class CFrameStatistics;

	}

	namespace Scripting::Support {
		class CScriptDirectoryWatcher;
	}
	namespace Scripting::Bindings {
		class CGameScriptBinder;
	}
	namespace UI::Screens {
		class CMainMenuContext;
	}
	namespace UI::Support {
		class CGUIErrorHandler;
	}
	namespace Graphics::Camera {
		class CCameraControl;
	}
	namespace Audio {
		class CSpeachManager;
	}
	namespace Runtime::Jobs {
		class CProcessGameJob;
		class CRenderGUIJob;
	}
	namespace Runtime::Console {
		class CConsole;
	}
	namespace Runtime::Support {
		class CDispatcher;
	}
	namespace Runtime::Application {
		class SessionStateRecord;

		class __declspec(novtable) CMainControl :public Support::CDIEngineInterface {
		public:
			Diagnostics::CTimeKeeperDebugOutput* timeKeeperDebugOutput;
			Diagnostics::CGameInfoDebugOutput* gameInfoDebugOutput;
			Diagnostics::CFrameStatistics* frameStatistics;
			Graphics::Camera::CCameraControl* cameraControl;
			uint64_t : 64;//unknown bytes
			std::vector<Placeholder<4>> unknownVectorTrivial4;
			uint64_t : 64;//unknown bytes
			uint32_t : 32;//unknown bytes
			unsigned char shutdownRequested;
			unsigned char flagAtOffset0x0x55;
			unsigned char flagAtOffset0x56;
			uint8_t : 8;//unknown bytes
			void* renderState;
			Placeholder<0x20> unknown32Bytes;
			Placeholder<16> unrecovered_std_Tree;
			Placeholder<0x10> unknown16Bytes;
			Placeholder<24> unrecovered_std_vector;
			Placeholder<0x18> unknown24Bytes;
			Audio::CSpeachManager* speachManager;
			Placeholder<0xC> unknown16Bytes2;
			Placeholder<0x18> unknown24Bytes2;
			uint32_t : 32;//unknown bytes
			Core::Strings::CRDStringW unknownWString;
			World::Management::CGameEngine* gameEngine;
			Placeholder<0x58> unknown88Bytes;
			Network::mgwa::CMetaGameWebAdapterImpl* metaGameWebAdapter;
			Placeholder<0x20> unknown32Bytes2;
			Placeholder<0x10> unrecovered_std_Tree2;
			Placeholder<0x38> unknown56Bytes;
			Console::CConsole* console;
			Support::CDispatcher* dispatcher;

			uint64_t : 64;//unknown bytes
			Placeholder<0x10> unrecovered_std_Tree3;
			Placeholder<0x10> unrecovered_std_Tree4;
			Placeholder<0x10> unrecovered_std_Tree5;
			uint64_t : 64;//unknown bytes
			int32_t controllDispatchGate;
			int32_t ControllDispatchTimeout;
			uint64_t : 64;//unknown bytes
			CRITICAL_SECTION criticalSection;
			uint64_t : 64;//unknown bytes
			Core::Strings::CRDString unknownString;
			Placeholder<0x40> unknown64Bytes;
			CGameApp* gameApp;
			uint8_t : 8;//unknown bytes
			uint8_t  workerModeResumePending;
			uint16_t : 16;//unknown bytes
			uint32_t pendingWidth;
			uint32_t pendingHeight;
			uint32_t pendingWindowMode;
			uint32_t pendingDisplayParameter;
			uint8_t dispplayChangePending;
			Placeholder<0x33> unknown51Bytes;
			Placeholder <0x28> unknown40Bytes;// unknown type: layout recovered so far 2 pointer, 4 uint64_t
			Placeholder <0x28> unknown40Bytes1;// unknown type: layout recovered so far 2 pointer, 4 uint64_t
			Placeholder <0x28> unknown40Bytes2;// unknown type: layout recovered so far 2 pointer, 4 uint64_t
			Placeholder <0x28> unknown40Bytes3;// unknown type: layout recovered so far 2 pointer, 4 uint64_t
			Placeholder <0x28> unknown40Bytes4;// unknown type: layout recovered so far 2 pointer, 4 uint64_t
			Placeholder <0x28> unknown40Bytes5;// unknown type: layout recovered so far 2 pointer, 4 uint64_t
			uint64_t : 64;//unknown bytes
			Core::Strings::CRDString unknownString2;
			Placeholder<0x58> unknown88Bytes2;
			Gameplay::Triggers::CTriggerEngine* triggerEngine;
			uint64_t : 64;//unknown bytes
			Gameplay::Players::CPlayerProfile* playerProfile;
			Runtime::Jobs::CProcessGameJob* processGameJob;
			Runtime::Jobs::CRenderGUIJob* renderGUIJob;
			uint32_t exitAction;
			uint32_t lastFraneTickMs;
			uint64_t : 64;//unknown bytes
			Placeholder<0x38> unknown56Bytes2;
			Placeholder<0x38> unknown56Bytes3;
			Placeholder<0x18> unknown24Bytes3;
			UI::Screens::CMainMenuContext* mainMenuContext;
			Gameplay::Quests::Core::CDailyQuestManager* dailyQuestManager;
			void* createParameters;//unknown layout
			Scripting::Bindings::CGameScriptBinder* gameScriptBinder;
			SessionStateRecord* sessionStateRecord;
			UI::Support::CGUIErrorHandler* guiScriptingErrorHandler;
			Scripting::Support::CScriptDirectoryWatcher* scriptDirectoryWatcher;
			Placeholder<0x30> unknown48Bytes;
			Network::Social::CFriendSystem* friendSystem;
			Network::Platform::CAddonIntro* addonIntro;
			Network::Platform::CAddonChecker* addonChecker;
			Placeholder<0x18> unrecovered_std_vector2;
			Core::Strings::CRDStringW unknownWString2;
			Placeholder<0x10> unknown16Bytes3;
			CRITICAL_SECTION criticalSection2;
			Placeholder<0x18> unknown24Bytes4;
			Core::Strings::CRDStringW unknownWString3;
			Placeholder<0x10> unknown16Bytes4;
			Core::Strings::CRDString* unknownWString4;
			uint64_t : 64;//unknown bytes
			void* identityText;//unknown layout
			Gameplay::Items::CItemManager* itemManager;
			Placeholder<0x38> unknown56Bytes4;
			Placeholder < 0xa8 / 3 > invitationContexts[3];
			Placeholder<0x20> unknown32Bytes3;
			Gameplay::Strategy::CServerPHPImplementation* serverPHPImplementation;
			Placeholder<0xc> unknown12Bytes;
			uint32_t : 32;//unknown bytes
			~CMainControl() = delete;
			// Inherited via CDIEngineInterface
			__declspec(dllimport) bool FilterKey(UI::Support::CKeyDef* key) override;
			__declspec(dllimport) bool FilterMouse(UI::Support::DIInputPoint8* position) override;
			__declspec(dllimport) void* ScalarDeletingDestructor(unsigned int DeleteFlag) override;

		};
	}

}

// Binding initializers generated by generate_msvc_bindings.py.
namespace A5Ext::AddressLibrary {
	void Initialize_CMainControlBindings();
}
