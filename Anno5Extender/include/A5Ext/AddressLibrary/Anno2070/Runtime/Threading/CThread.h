#pragma once
#include <cstdint>
#include <Windows.h>
#include "AddressLibrary/AddressTemplate.h"
#include "Macros.h"
namespace A5Ext::AddressLibrary::Anno2070::Runtime::Threading
{
	class __declspec(novtable) CThread
	{
	public:
		virtual AnnoBinding void* ScalarDeletingDestructor(uint32_t delete_flags);
		virtual AnnoBinding uint32_t RunLoop(uint64_t argument /*might be pointer*/);
		virtual AnnoBinding void unknown_0x10(); //prepare
		virtual AnnoBinding void unknown_0x18();//step
		virtual AnnoBinding void unknown_0x20();//stopped
		HANDLE threadHandle;
		DWORD threadId;
		uint8_t loopEnabled;
		uint8_t : 8;//unknown byte
		uint16_t : 16;//unknown bytes
	};
}