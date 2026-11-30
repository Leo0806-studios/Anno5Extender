#pragma once
#include <cstdint>
#include "Macros.h"
namespace A5Ext::AddressLibrary::Anno2070::Graphics::Rendering
{
	class CDirect3D
	{
	public:
		AnnoBinding virtual void* ScalarDeletingDestructor(uint32_t deleteFlag);
		AnnoBinding virtual void UnknownFunction1();
		AnnoBinding virtual void UnknownFunction2();
		AnnoBinding virtual void UnknownFunction3();
		AnnoBinding virtual void UnknownFunction4();
		AnnoBinding virtual void UnknownFunction5();
		AnnoBinding virtual void UnknownFunction6();
		AnnoBinding virtual void UnknownFunction7();
		AnnoBinding virtual float ReturnZeroScalarFloat();
		AnnoBinding virtual uint8_t GetBackendFamilyByte();
		AnnoBinding virtual void UnknownFunction10();
		AnnoBinding virtual void UnknownFunction11() = 0;
		AnnoBinding virtual uint64_t Initialize(void* pParam);//TODO: Find out what the parameter is


	};
}