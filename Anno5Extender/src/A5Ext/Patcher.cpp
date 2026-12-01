#include "AddressLibrary/Anno2070/Runtime/Application/CGameApp.h"
#include "Patcher.h"
#include "Log.h"
namespace A5Ext {


	A5Ext::Patcher::BinaryPatch::RaiiMemProtectionGuard::RaiiMemProtectionGuard(uint64_t address, size_t size) : address(address), size(size) {
		auto result = VirtualProtect(reinterpret_cast<void*>(address), size, PAGE_EXECUTE_READWRITE, &oldProtection);
		if (!result) {
			throw std::runtime_error("Failed to change memory protection");
		}


	}
	 Patcher::BinaryPatch::RaiiMemProtectionGuard::~RaiiMemProtectionGuard() {
		DWORD temp;
		VirtualProtect(reinterpret_cast<void*>(address), size, oldProtection, &temp);
	}
	 Patcher::Patch::Patch(uint64_t address, std::vector<uint8_t> bytes) {
		patch = BinaryPatch(address, bytes);
		type = PatchType::BinaryPatch;
	}
	 Patcher::Patch::Patch(uint64_t address, void* lambda, HookPoint point) {
		switch (point) {
			case HookPoint::Inline:
				patch = safetyhook::create_inline(address, lambda);
				type = PatchType::InlineHook;
				break;
			case HookPoint::Mid:
				//we know that lambda is valid so we can just cast it to the correct type and pass it to the create_mid function
				patch = safetyhook::create_mid(address, std::bit_cast<safetyhook::MidHookFn>(lambda));
				type = PatchType::MidHook;
				break;
			case HookPoint::Vmt:
				throw NotImplementedException("Vmt hooks are not implemented yet");
				break;
		}


	}
	Patcher::BinaryPatch::BinaryPatch(uintptr_t address, std::vector<uint8_t> bytes)
	{
		if (bytes.empty()) {
			throw std::invalid_argument("Bytes vector cannot be empty");
		}
		if (bytes.size() > 0x1000) {
			throw std::invalid_argument("Bytes vector cannot be larger than 0x1000 bytes");
		}
		bool crossesPageBoundary = (address & 0xFFF) + bytes.size() > 0x1000;
		this->CrossesPageBoundary = crossesPageBoundary;
		oldBytes.resize(bytes.size());
		//we need to save the old bytes before we overwrite them
		if (CrossesPageBoundary) {
			//we need to split the patch into two parts
			size_t firstPartSize = 0x1000 - (address & 0xFFF);
			std::vector<uint8_t> firstPart(bytes.begin(), bytes.begin() + static_cast<int64_t>(firstPartSize));
			std::vector<uint8_t> secondPart(bytes.begin() + static_cast<int64_t>(firstPartSize), bytes.end());
			{
				RaiiMemProtectionGuard guard(address, firstPartSize);
				memcpy(oldBytes.data(), reinterpret_cast<void*>(address), firstPartSize);
				memcpy(reinterpret_cast<void*>(address), firstPart.data(), firstPartSize);
			}
			{
				RaiiMemProtectionGuard guard(address + firstPartSize, secondPart.size());
				memcpy(oldBytes.data() + firstPartSize, reinterpret_cast<void*>(address + firstPartSize), secondPart.size());
				memcpy(reinterpret_cast<void*>(address + firstPartSize), secondPart.data(), secondPart.size());
			}

		}
		else {
			RaiiMemProtectionGuard guard(address, bytes.size());
			memcpy(oldBytes.data(), reinterpret_cast<void*>(address), bytes.size());
			memcpy(reinterpret_cast<void*>(address), bytes.data(), bytes.size());
		}

		this->address = address;
	}
	Patcher::BinaryPatch::~BinaryPatch()
	{
		try {
			if (CrossesPageBoundary) {
				size_t firstPartSize = 0x1000 - (address & 0xFFF);
				{
					RaiiMemProtectionGuard guard(address, firstPartSize);
					memcpy(reinterpret_cast<void*>(address), oldBytes.data(), firstPartSize);
				}
				{
					RaiiMemProtectionGuard guard(address + firstPartSize, oldBytes.size() - firstPartSize);
					memcpy(reinterpret_cast<void*>(address + firstPartSize), oldBytes.data() + firstPartSize, oldBytes.size() - firstPartSize);
				}
			}
			else {
				RaiiMemProtectionGuard guard(address, oldBytes.size());
				memcpy(reinterpret_cast<void*>(address), oldBytes.data(), oldBytes.size());
			}
		}
		catch (const std::exception& e) {
			Logger::GlobalLog("Exception in BinaryPatch destructor: " + std::string(e.what()));
		}
		catch (...) {
			Logger::GlobalLog("Unknown exception in BinaryPatch destructor");
		}
	}


	std::unordered_map<uint64_t, std::vector<Patcher::Patch>> Patcher::patches;
}
