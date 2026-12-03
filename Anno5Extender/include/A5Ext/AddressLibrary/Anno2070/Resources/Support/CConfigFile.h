#pragma once
#include "AddressLibrary/AddressTemplate.h"
#include "Macros.h"
namespace A5Ext::AddressLibrary::Anno2070::Resources::Support
{
	class __declspec(novtable) CConfigFile {
	public:
		void* ownedParser;
		AnnoBinding virtual void* ScalarDeletingDestructor(uint32_t deleteFlag);
		AnnoBinding void DestroyStorage();

	};
}