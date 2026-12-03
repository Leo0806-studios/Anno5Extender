#pragma once
#include <cstdint>
#include <vector>
#include "Macros.h"
namespace A5Ext::AddressLibrary::Anno2070::Memory::Pools {
	template <typename T>
	class CFreeingObjectPool {
	public:
		uint64_t blockCapacity; // hypothesis: the number of T instances that can be stored in a single block of memory
		std::vector<T*> ownedBlocks;//hypothesis: each vector eleemnt is a pointer to a block of memory that can hold multiple instances of T
		std::vector<T*> freeObjects; // hypothesis: each vector element is a pointer to a free instance of T inside a block  that can be reused
		virtual void* ScalarDeletingDestructor(uint32_t delete_flags);
	};
}
