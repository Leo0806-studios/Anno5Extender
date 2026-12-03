#pragma once
#include <cstdint>
#include <bit>
#include <type_traits>
#include "Module.h"
#include <concepts>
#include <type_traits>
namespace  A5Ext::AddressLibrary {
	
	template <uint64_t RVA, typename T>
	class AddressTemplate {
				static constexpr uint64_t rva = RVA;
		using type = T;
		inline static uint64_t address = 0;
		inline static T* pointer = nullptr;
	public:

		static T Get() requires std::is_function_v<std::remove_pointer_t<T>> {
			if (address == 0) {
				address = Module::GetInstance().GetBaseAddress() + rva;
				pointer = std::bit_cast<T*>(address);
			}
			return std::bit_cast<T>(address);
		}
		static T& Get() requires (!std::is_function_v<std::remove_pointer_t<T>>) {
			if (address == 0) {
				address = Module::GetInstance().GetBaseAddress() + rva;
				pointer = std::bit_cast<T*>(address);
			}
			return *pointer;
		}

	};
	template< auto memberFunc,typename T>
	struct ValueSmuggler {
		static T value;
	};
	using Undefined = void;
	using Undefined8 = uint64_t;
	using Undefined4 = uint32_t;
	using Undefined2 = uint16_t;
	using Undefined1 = uint8_t;

	template <size_t N>
	class BlockingPlaceholder {

		uint8_t data[N];
	public:
		BlockingPlaceholder() {
			static_assert(N > 0, "BlockingPlaceholder size must be greater than 0");
			static_assert(N != N, "Remove all BlockingPlaceholders from the code");
		}
	};
	template <size_t N>
	class Placeholder {
		uint8_t data[N];
	public:
		consteval static  void check() {
			static_assert(N > 0, "Placeholder size must be greater than 0");
		}
	};
	template<typename ret, typename self, typename...args>
	ret callVtableSlot(self* obj, size_t slot, args ... a) {
		void** vtable = *reinterpret_cast<void***>(obj);
		using funcV = ret(*)(self*, args...);
		funcV func = reinterpret_cast<funcV>(vtable[slot]);
		return func(obj, a...);

	}

	//template specalize this with the type whos functions you want to bind, then write a derfault constructor for it and create a global instance.
	template<typename Key>
	class BindingStatic {
		size_t GetAddress(size_t rva) {
			return Module::GetInstance().GetBaseAddress() + rva;
		}

	};
	inline  void Unbound() {
		std::abort();
	}
	using DllEntry = void(*)(void);



	template<typename T>
	class EngineObject {
		alignas(alignof(T)) unsigned char Storage[sizeof(T)];
	public:
		EngineObject()noexcept(std::is_nothrow_default_constructible_v<T>) requires std::is_default_constructible_v<T> {
			static_assert(sizeof(Storage) == sizeof(T), "Storage size must match the size of T");
			new (Storage) T();
		}

		EngineObject(const EngineObject& other)noexcept(std::is_nothrow_copy_constructible_v<T>) requires  std::is_copy_constructible_v<T> {
			static_assert(sizeof(Storage) == sizeof(T), "Storage size must match the size of T");
			new (Storage) T(other.Storage);
		}
		EngineObject(EngineObject&& other)noexcept(std::is_nothrow_move_constructible_v<T>) requires std::is_move_constructible_v<T> {
			static_assert(sizeof(Storage) == sizeof(T), "Storage size must match the size of T");
			new (Storage) T(std::move(other.Storage));
		}

		EngineObject& operator=(const EngineObject& other)noexcept(std::is_nothrow_copy_assignable_v<T>) requires std::is_copy_assignable_v<T> {
			static_assert(sizeof(Storage) == sizeof(T), "Storage size must match the size of T");
			*reinterpret_cast<T*>(Storage) = other.Storage;
			return *this;
		}
		EngineObject& operator=(EngineObject&& other)noexcept(std::is_nothrow_move_assignable_v<T>) requires std::is_move_assignable_v<T> {
			static_assert(sizeof(Storage) == sizeof(T), "Storage size must match the size of T");
			*reinterpret_cast<T*>(Storage) = std::move(other.Storage);
			return *this;
		}
		~EngineObject() noexcept(std::is_nothrow_destructible_v<T>)
			requires (
				requires(T t) {
			t.~T();
		} ||
				requires(T t, int i) {
			t.ScalarDeletingDestructor(i);
		}
			)
		{
			static_assert(sizeof(Storage) == sizeof(T),
				"Storage size must match the size of T");

			if constexpr (requires(T t) {
				t.~T();
			}) {
				reinterpret_cast<T*>(Storage)->~T();
			}
			else if constexpr (requires(T t, int i) {
				t.ScalarDeletingDestructor(i);
			}) {
				reinterpret_cast<T*>(Storage)->ScalarDeletingDestructor(0);
			}
		}

		T& Get() {
			return *reinterpret_cast<T*>(Storage);
		}
		const T& Get() const {
			return *reinterpret_cast<const T*>(Storage);
		}

	};
}
