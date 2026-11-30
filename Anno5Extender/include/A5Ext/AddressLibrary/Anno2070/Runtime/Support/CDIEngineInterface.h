#pragma once
#include "AddressLibrary/AddressTemplate.h"
namespace A5Ext::AddressLibrary::Anno2070{
	namespace UI::Support {
		class CKeyDef;
		class DIInputPoint8;
	}
	namespace Runtime::Support {
		class __declspec(novtable) CDIEngineInterface {
		public:
			virtual bool FilterKey(UI::Support::CKeyDef* key) = 0;
			virtual bool FilterMouse(UI::Support::DIInputPoint8* position /*should be DIInputPoint8* still needs to be put in correct namespace */) = 0;
			virtual void* ScalarDeletingDestructor(unsigned int DeleteFlag) = 0;//stfu intellisense. this is the virtual destructor
		};
	}
}