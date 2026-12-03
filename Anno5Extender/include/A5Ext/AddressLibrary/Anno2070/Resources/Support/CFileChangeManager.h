#pragma once
#include <cstdint>
#include <Windows.h>
#include "AddressLibrary/AddressTemplate.h"
#include "Macros.h"
namespace A5Ext::AddressLibrary::Anno2070::Resources::Support
{
	class CFileChangeManager
	{
	public:
		uint64_t unknown1;
		uint32_t unknown2;
		CRITICAL_SECTION criticalSection;
		uint32_t : 32;//unknown bytes

		AnnoDll virtual void* ScalarDeletingDestructor(uint32_t delete_flags);
	};
}