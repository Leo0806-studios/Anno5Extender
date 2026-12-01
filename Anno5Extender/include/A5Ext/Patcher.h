#pragma once
#include <concepts>
#include <cstddef>
#include <safetyhook.hpp>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>
#include "AddressLibrary/AddressTemplate.h"
#include "Macros.h"
#include "NotImplementedException.h"

namespace A5Ext {
	template <typename T>
	concept IsSimpleLambdaOrFunction = requires (T t, void* ptr) {
		ptr = reinterpret_cast<void*>(t);
	} || std::is_function_v<std::remove_pointer_t<T>> || requires(T t, void* ptr) {
		ptr = +t;
	};
	class Patcher {
	public:
		enum class HookPoint {
			Inline, ///modifies the first few bytes of a function to jump to a custom function
			Mid, ///modifies a few bytes in the middle of a function to jump to a custom function
			Vmt ///modifies a vtable entry to point to a custom function
		};
		struct PatcherResult {
			bool succsess;
			std::pair<uint64_t, size_t> key; //first is the address of the function, second is the index of the patch in the vector of patches for that function
		};
	private:
		class BinaryPatch {
			class RaiiMemProtectionGuard {
				uint64_t address;
				size_t size;
				DWORD oldProtection;
			public:
				AnnoDll RaiiMemProtectionGuard(uint64_t address, size_t size);
				AnnoDll ~RaiiMemProtectionGuard();
			};
			std::vector <uint8_t> oldBytes;
			bool CrossesPageBoundary;
			uintptr_t address;
		public:
			AnnoDll BinaryPatch(uintptr_t address, std::vector<uint8_t> bytes);
			AnnoDll ~BinaryPatch();
		};
		class Patch {
		public:
			enum class PatchType {
				BinaryPatch,///modifies a single byte or a range of bytes directly. conflicts with all other kinds of patches
				InlineHook, ///
				MidHook,///
				VmtHook///
			};
		private:
			std::variant<safetyhook::InlineHook, safetyhook::MidHook, safetyhook::VmtHook, BinaryPatch> patch;
			PatchType type;
			Patch(const Patch&) = delete;
			Patch(Patch&& other) noexcept : patch(std::move(other.patch)), type(other.type) {}
			Patch& operator=(const Patch&) = delete;
			Patch& operator=(Patch&& other) noexcept {
				if (this != &other) {
					patch = std::move(other.patch);
					type = other.type;
				}

				return *this;
			}
			AnnoDll Patch(uint64_t address, std::vector<uint8_t> bytes);
			AnnoDll Patch(uint64_t address, void* lambda, HookPoint point);
		};


		AnnoDll static  std::unordered_map<uint64_t, std::vector<Patch>> patches;
	public:
		template <auto func, HookPoint point, typename T>
		static PatcherResult HookFunction(T lambda) requires IsSimpleLambdaOrFunction<decltype(lambda)> && (point == HookPoint::Mid) && (std::is_convertible_v<T, safetyhook::MidHookFn> || std::is_same_v<T, safetyhook::MidHookFn>) {
			size_t funcAddress = std::bit_cast<size_t>(AddressLibrary::ValueSmuggler<func, AddressLibrary::DllEntry>::value);
			auto doesExist = patches.find(funcAddress);
			if (doesExist == patches.end()) {
				Patch patch(funcAddress, lambda, point);
				patches[funcAddress] = { patch };
				return { true, funcAddress, 0 };
			}
			bool foundBinaryPatch = doesExist->second.end() != std::ranges::find_if(doesExist->second, [](const Patch& p) {
				return std::holds_alternative<BinaryPatch>(p);
				});
			if (foundBinaryPatch) {
				return { false, funcAddress, 0 };
			}
			Patch patch(funcAddress, lambda, point);
			doesExist->second.emplace_back(patch);

			return { true, funcAddress,doesExist->second.size() - 1 };
		}



		template <auto func, HookPoint point, typename T>
		static PatcherResult HookFunction(T lambda) requires IsSimpleLambdaOrFunction<decltype(lambda)> && (point == HookPoint::Inline) {
			size_t funcAddress = std::bit_cast<size_t>(AddressLibrary::ValueSmuggler<func, AddressLibrary::DllEntry>::value);
			auto doesExist = patches.find(funcAddress);
			if (doesExist == patches.end()) {
				Patch patch(funcAddress, lambda, point);
				patches[funcAddress] = { patch };
				return { true, funcAddress, 0 };
			}
			bool foundBinaryPatch = doesExist->second.end() != std::ranges::find_if(doesExist->second, [](const Patch& p) {
				return std::holds_alternative<BinaryPatch>(p);
				});
			if (foundBinaryPatch) {
				return { false, funcAddress, 0 };
			}
			Patch patch(funcAddress, lambda, point);
			doesExist->second.emplace_back(patch);

			return { true, funcAddress,doesExist->second.size() - 1 };
		}
		template<auto func, size_t  vtableIndex, typename T, typename T2>
		static PatcherResult HookFunction(T lambda, T2* ObjectInstance) requires IsSimpleLambdaOrFunction<decltype(lambda)> {
			throw NotImplementedException("Vmt hooks are not implemented yet");
			return true;
		}

		template <auto func>
		static PatcherResult PatchFunction(int64_t offset, std::vector<uint8_t> bytes) {
			size_t funcAddress = std::bit_cast<size_t>(AddressLibrary::ValueSmuggler<func, AddressLibrary::DllEntry>::value);
			auto doesExist = patches.find(funcAddress);
			if (doesExist == patches.end()) {
				Patch patch(funcAddress, offset, bytes);
				patches[funcAddress] = { patch };
				return { true, funcAddress, 0 };
			}
			if (doesExist->second.end() != std::ranges::find_if(doesExist->second, [](const Patch& p) {
				return std::holds_alternative<safetyhook::InlineHook>(p.patch) 
					|| std::holds_alternative<safetyhook::MidHook>(p.patch)
					|| std::holds_alternative<safetyhook::VmtHook>(p.patch);
																})) {
				return { false, funcAddress, 0 };
			}
			Patch patch(funcAddress, offset, bytes);
			doesExist->second.emplace_back(patch);

			return { true, funcAddress,doesExist->second.size() - 1 };
		}

		template<auto func, HookPoint point>
		static PatcherResult RemoveHook(std::pair<uint64_t, size_t> key) requires (point != HookPoint::Vmt) {
			auto it = patches.find(key.first);
			if (it == patches.end()) {
				return { false, key.first, 0 };
			}
			it->second.erase(it->second.begin() + key.second);
			if (it->second.empty()) {
				patches.erase(it);
			}
			return { true, key.first, 0 };
		}
		template <auto func, size_t vtableIndex, typename T >
		static PatcherResult RemoveHook(std::pair<uint64_t, size_t> key, T* ObjectInstance) {
			throw NotImplementedException("Vmt hooks are not implemented yet");	
			return { true, key.first, 0 };
		}
		template <auto func>
		static PatcherResult RemovePatch(std::pair<uint64_t, size_t> key) {
			auto it = patches.find(key.first);
			if (it == patches.end()) {
				return { false, key.first, 0 };
			}
			it->second.erase(it->second.begin() + key.second);
			if (it->second.empty()) {
				patches.erase(it);
			}
			return { true, key.first, 0 };
		}

	};


}

