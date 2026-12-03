#pragma once
#pragma warning(push,0)
#include <Windows.h>
#pragma warning(pop)
#include <vector>
#include <cstdint>
#include <unordered_map>
#include  <string>
#include <array>
#include "Macros.h"
namespace A5Ext {
#pragma warning(push)
#pragma warning(disable:4820)
	class Plugin {
		bool(AnnoPluginAbi* init)();
		void(AnnoPluginAbi* shutdown)();
		std::string pluginName;
		HMODULE moduleHandle = nullptr;
		bool initialized = false;
		std::array<uint8_t, 256 / 8> sha256{{0}};
		uint64_t version = 0;
	public:
		Plugin(HMODULE moduleHandle, const std::string& pluginName);
		bool Init() {
			if (init) {
				initialized = init();
				return initialized;
			}
			return false;
		}
		void Shutdown() {
			if (initialized && shutdown) {
				shutdown();
				initialized = false;
			}
		}
		const std::array<uint8_t, 256 / 8>& GetSha256() const {
			return sha256;
		}
		uint64_t GetVersion() const {
			return version;
		}
		const std::string& GetName() {
			return pluginName;
		}
	};

#pragma warning(pop)
	class PluginRegistry {
		std::unordered_map<std::string, Plugin*> plugins;
	public:
		AnnoDll static PluginRegistry& GetInstance();
		AnnoDll void AddPlugin(const std::string& name, Plugin* plugin);
		AnnoDll void InitAllPlugins();
		AnnoDll void ShutdownAllPlugins();
		AnnoDll void ClearPlugins();
		AnnoDll bool RemovePlugin(const std::string& plugin);
		AnnoDll Plugin* GetPlugin(const std::string& name);

		AnnoDll void LoadAndRegisterPluginsFromDirectory(const std::string& directoryPath);
		AnnoDll bool HasPlugin(const std::string& name) {
			return plugins.contains(name);
		}
		AnnoDll bool HasPlugin(const std::array<uint8_t, 256 / 8>& sha256) {
			auto it = std::ranges::find_if(plugins, [&sha256](const auto& pair) {
				const auto& plugin = pair.second;
				return plugin && plugin->GetSha256() == sha256;
				});
			return it != plugins.end();
		}
		AnnoDll bool HasPlugin(const std::string& name, uint64_t version) {
			auto it = std::ranges::find_if(plugins, [&name, version](const auto& pair) {
				const auto& plugin = pair.second;
				return plugin && pair.first == name && plugin->GetVersion() == version;
				});
			return it != plugins.end();
		}
	};
}