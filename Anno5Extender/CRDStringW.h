#pragma once
#include<string>
namespace A5Ext::AddressLibrary::Anno2070::Core::Strings {
	class CRDStringW {
	public:
		std::wstring str;
		void* auxiliaryAlloc;
		uint32_t auxiliaryState;
		uint32_t : 32;//unknown bytes //probably padding for aligment
	};
}