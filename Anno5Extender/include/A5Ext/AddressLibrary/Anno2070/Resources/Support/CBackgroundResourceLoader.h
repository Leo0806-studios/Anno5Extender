#pragma once
#include <vector>
#include "AddressLibrary/Anno2070/Runtime/Threading/CThread.h"
namespace A5Ext::AddressLibrary::Anno2070 {
	namespace Resources::Files
	{
		class __declspec(novtable) CBackgroundResourceLoader;
	}
	namespace Resources::Support
	{
		class __declspec(novtable) CBackgroundResourceLoader : public Runtime::Threading::CThread
		{
		public:
			AnnoBinding void* ScalarDeletingDestructor(uint32_t delete_flags)override;
			virtual AnnoBinding uint32_t RunLoop(uint64_t argument /*might be pointer*/);
			//virtual AnnoBinding void unknown_0x10();// same rva as in base vtable 
			virtual AnnoBinding void unknown_0x18()override;//step
			//virtual AnnoBinding void unknown_0x20();//stopped //same rva as in base vtable

			HANDLE workEvent;
			CRITICAL_SECTION qeueLock;
			CRITICAL_SECTION observerLock;
			std::vector<Files::CBackgroundResourceLoader*> observers;
			uint8_t resetEventWhenEmpty;
			uint8_t : 8; //unknown byte
			uint16_t : 16; //unknown bytes
			uint32_t : 32; //unknown bytes

			AnnoBinding bool QueueLayout( void* /*TODO verify type*/request);
			AnnoBinding bool RegisterObserver(Files::CBackgroundResourceLoader* observer);
			AnnoBinding void NotifyReady(void*/*TODO verify type*/ request);

		};
	}
}