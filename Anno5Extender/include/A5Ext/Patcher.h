#pragma once
#include <algorithm>
#include <bit>
#include <concepts>
#include <cstddef>
#include <limits>
#include <ranges>
#include <safetyhook.hpp>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <utility>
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
			Inline,
			Mid, 
			Vmt 
		};
		struct PatcherResult {
			bool succsess;
			std::pair<uint64_t, size_t> key; 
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
			BinaryPatch(const BinaryPatch&) = delete;
			BinaryPatch& operator=(const BinaryPatch&) = delete;
			AnnoDll BinaryPatch(BinaryPatch&& other) noexcept;
			AnnoDll BinaryPatch& operator=(BinaryPatch&& other) noexcept;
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
			friend class Patcher;
			std::variant<safetyhook::InlineHook, safetyhook::MidHook, safetyhook::VmtHook, BinaryPatch> patch;
			PatchType type;
		public:
			~Patch() = default;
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
		private:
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
				void* callback;
				if constexpr (std::is_pointer_v<T>) callback = reinterpret_cast<void*>(lambda);
				else callback = reinterpret_cast<void*>(+lambda);
				Patch patch(funcAddress, callback, point);
				patches[funcAddress].push_back(std::move(patch));
				return { true,{ funcAddress, 0 } };
			}
			bool foundBinaryPatch = doesExist->second.end() != std::ranges::find_if(doesExist->second, [](const Patch& p) {
				return std::holds_alternative<BinaryPatch>(p.patch);
				});
			if (foundBinaryPatch) {
				return { false,{ funcAddress, 0 } };
			}
			void* callback;
			if constexpr (std::is_pointer_v<T>) callback = reinterpret_cast<void*>(lambda);
			else callback = reinterpret_cast<void*>(+lambda);
			Patch patch(funcAddress, callback, point);
			doesExist->second.emplace_back(std::move(patch));

			return { true,{ funcAddress,doesExist->second.size() - 1 } };
		}



		template <auto func, HookPoint point, typename T>
		static PatcherResult HookFunction(T lambda) requires IsSimpleLambdaOrFunction<decltype(lambda)> && (point == HookPoint::Inline) {
			size_t funcAddress = std::bit_cast<size_t>(AddressLibrary::ValueSmuggler<func, AddressLibrary::DllEntry>::value);
			auto doesExist = patches.find(funcAddress);
			if (doesExist == patches.end()) {
				void* callback;
				if constexpr (std::is_pointer_v<T>) callback = reinterpret_cast<void*>(lambda);
				else callback = reinterpret_cast<void*>(+lambda);
				Patch patch(funcAddress, callback, point);
				patches[funcAddress].push_back(std::move(patch));
				return { true,{ funcAddress, 0 } };
			}
			bool foundBinaryPatch = doesExist->second.end() != std::ranges::find_if(doesExist->second, [](const Patch& p) {
				return std::holds_alternative<BinaryPatch>(p.patch);
				});
			if (foundBinaryPatch) {
				return { false,{ funcAddress, 0 } };
			}
			void* callback;
			if constexpr (std::is_pointer_v<T>) callback = reinterpret_cast<void*>(lambda);
			else callback = reinterpret_cast<void*>(+lambda);
			Patch patch(funcAddress, callback, point);
			doesExist->second.emplace_back(std::move(patch));

			return { true,{ funcAddress,doesExist->second.size() - 1 } };
		}
		template<auto func, size_t  vtableIndex, typename T, typename T2>
		static PatcherResult HookFunction(T lambda, T2* ObjectInstance) requires IsSimpleLambdaOrFunction<decltype(lambda)> {
			throw NotImplementedException("Vmt hooks are not implemented yet");
			return { true,{ 0, 0 } };
		}

		template <auto func>
		static PatcherResult PatchFunction(int64_t offset, std::vector<uint8_t> bytes) {
			size_t funcAddress = std::bit_cast<size_t>(AddressLibrary::ValueSmuggler<func, AddressLibrary::DllEntry>::value);
			uintptr_t patchAddress;
			if (offset >= 0) {
				auto delta = static_cast<uint64_t>(offset);
				if (delta > (std::numeric_limits<uintptr_t>::max)() - funcAddress) throw std::overflow_error("Patch offset overflow");
				patchAddress = funcAddress + delta;
			}
			else {
				auto delta = static_cast<uint64_t>(-(offset + 1)) + 1;
				if (delta > funcAddress) throw std::overflow_error("Patch offset underflow");
				patchAddress = funcAddress - delta;
			}
			auto doesExist = patches.find(funcAddress);
			if (doesExist == patches.end()) {
				Patch patch(patchAddress, std::move(bytes));
				patches[funcAddress].push_back(std::move(patch));
				return { true,{ funcAddress, 0 } };
			}
			if (doesExist->second.end() != std::ranges::find_if(doesExist->second, [](const Patch& p) {
				return std::holds_alternative<safetyhook::InlineHook>(p.patch)
					|| std::holds_alternative<safetyhook::MidHook>(p.patch)
					|| std::holds_alternative<safetyhook::VmtHook>(p.patch);
																})) {
				return { false,{ funcAddress, 0 } };
			}
			Patch patch(patchAddress, std::move(bytes));
			doesExist->second.emplace_back(std::move(patch));

			return { true,{ funcAddress,doesExist->second.size() - 1 } };
		}

		template<auto func, HookPoint point>
		static PatcherResult RemoveHook(std::pair<uint64_t, size_t> key) requires (point != HookPoint::Vmt) {
			auto expected = std::bit_cast<uint64_t>(AddressLibrary::ValueSmuggler<func, AddressLibrary::DllEntry>::value);
			if (key.first != expected) return { false,{ key.first, 0 } };
			auto it = patches.find(key.first);
			if (it == patches.end() || key.second >= it->second.size()) {
				return { false,{ key.first, 0 } };
			}
			it->second.erase(it->second.begin() + key.second);
			if (it->second.empty()) {
				patches.erase(it);
			}
			return { true,{ key.first, 0 } };
		}
		template <auto func, size_t vtableIndex, typename T >
		static PatcherResult RemoveHook(std::pair<uint64_t, size_t> key, T* ObjectInstance) {
			throw NotImplementedException("Vmt hooks are not implemented yet");
			return { true,{ key.first, 0 } };
		}
		template <auto func>
		static PatcherResult RemovePatch(std::pair<uint64_t, size_t> key) {
			auto expected = std::bit_cast<uint64_t>(AddressLibrary::ValueSmuggler<func, AddressLibrary::DllEntry>::value);
			if (key.first != expected) return { false,{ key.first, 0 } };
			auto it = patches.find(key.first);
			if (it == patches.end() || key.second >= it->second.size()) {
				return { false,{ key.first, 0 } };
			}
			it->second.erase(it->second.begin() + key.second);
			if (it->second.empty()) {
				patches.erase(it);
			}
			return { true,{ key.first, 0 } };
		}

	};


}

