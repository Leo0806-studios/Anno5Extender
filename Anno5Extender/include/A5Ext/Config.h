#pragma once
#include <filesystem>
#include <ini/ini.h>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <toml++/toml.hpp>
#include <type_traits>
#include <variant>
#include "Macros.h"
namespace A5Ext {
#pragma warning(push)
#pragma warning(disable:4820)
	class ConfigIOException : public std::runtime_error {
	public:
		ConfigIOException(const std::string& message) : std::runtime_error(message) {}
	};
	class ConfigFormatMismatchException : public std::runtime_error {
	public:
		ConfigFormatMismatchException(const std::string& message) : std::runtime_error(message) {}
	};
	class ConfigParseException : public std::runtime_error {
	public:
		ConfigParseException(const std::string& message) : std::runtime_error(message) {}
	};
	class Config {
	public:
		enum class ConfigFormat {
			INI,
			JSON,
			TOML
		};
		class InConfigPath {
			std::vector<std::variant<std::string, size_t>> path;
			size_t index = 0;
		public:

			AnnoDll InConfigPath& operator/(const std::string& subPath);
			AnnoDll InConfigPath& operator[](size_t index);
			AnnoDll std::variant<std::string, size_t> getCurrent() const;
			AnnoDll std::variant<std::string, size_t> getNext()&&;
			AnnoDll bool hasNext() const;

		};
	private:
		std::variant<nlohmann::json, toml::table, inih::INIReader> configData;
		bool writeOnDestruction = false;
		ConfigFormat format;
		std::filesystem::path configPath;
		AnnoDll void LoadConfigFromFile();
		AnnoDll void  SaveConfigToFile();

		AnnoDll std::string GetStringFromJson(InConfigPath path) const;
		AnnoDll std::string GetStringFromToml(InConfigPath path) const;
		AnnoDll std::string GetStringFromIni(InConfigPath path) const;
		AnnoDll void SetStringInJson(InConfigPath path, const std::string& value);
		AnnoDll void SetStringInToml(InConfigPath path, const std::string& value);
		AnnoDll void SetStringInIni(InConfigPath path, const std::string& value);
	public:
		AnnoDll Config(std::string name, ConfigFormat format, std::string SubDirectory);

		AnnoDll Config(ConfigFormat format, std::filesystem::path absolutePath );
		AnnoDll Config(const Config&) = delete;
		AnnoDll Config(Config&&)noexcept;
		AnnoDll Config& operator=(const Config&) = delete;
		AnnoDll Config& operator=(Config&&)noexcept;
		AnnoDll ~Config();
		std::variant<nlohmann::json, toml::table, inih::INIReader>& GetRawData() {
			return configData;
		}
		AnnoDll std::string  GetString(InConfigPath path) const;
		template <typename T>
		T GetJsonProperty(InConfigPath path) const;

		AnnoDll void SetString(InConfigPath path, const std::string& value);
		template <typename T>
		void SetJsonProperty(InConfigPath path, const T& value);//TODO // requires T to be serializable to json

		AnnoDll std::filesystem::path GetConfigPath() const {
			return configPath;
		}
		AnnoDll bool DoesConfigFileExist() const {
			return std::filesystem::exists(configPath);
		}
		AnnoDll void CreateWithDefaultData(const std::variant<nlohmann::json, toml::table, inih::INIReader>& defaultData);
		AnnoDll void ExplicitReadConfig();
		AnnoDll void ExplicitWriteConfig();


		AnnoDll bool TogleWriteOnDestruction();



	};
	template<typename T>
	inline T Config::GetJsonProperty(InConfigPath path) const
	{
		if (format != ConfigFormat::JSON)
		{
			throw ConfigFormatMismatchException("GetJsonProperty can only be used with JSON configuration");
		}

		const auto& root = std::get<nlohmann::json>(configData);
		const auto* current = &root;
		auto currentPathPart = path.getCurrent();

		auto descend = [&current](const auto& pathPart)
			{
				using PathPart = std::decay_t<decltype(pathPart)>;

				if constexpr (std::is_same_v<PathPart, std::string>)
				{
					if (!current->is_object())
					{
						throw ConfigParseException("Expected a JSON object in configuration path");
					}

					current = &current->at(pathPart);
				}
				else
				{
					if (!current->is_array())
					{
						throw ConfigParseException("Expected a JSON array in configuration path");
					}

					current = &current->at(pathPart);
				}
			};

		while (true)
		{
			std::visit(descend, currentPathPart);

			if (!path.hasNext())
			{
				break;
			}

			currentPathPart = std::move(path).getNext();
		}

		return current->template get<T>();
	}

	template<typename T>
	inline void Config::SetJsonProperty(InConfigPath path, const T& value)
	{
		if (format != ConfigFormat::JSON)
		{
			throw ConfigFormatMismatchException("SetJsonProperty can only be used with JSON configuration");
		}

		auto& root = std::get<nlohmann::json>(configData);
		auto* current = &root;
		auto currentPathPart = path.getCurrent();

		auto descend = [&current](const auto& pathPart)
			{
				using PathPart = std::decay_t<decltype(pathPart)>;

				if constexpr (std::is_same_v<PathPart, std::string>)
				{
					if (!current->is_object() && !current->is_null())
					{
						throw ConfigParseException("Expected a JSON object in configuration path");
					}

					current = &(*current)[pathPart];
				}
				else
				{
					if (!current->is_array())
					{
						throw ConfigParseException("Expected a JSON array in configuration path");
					}

					current = &current->at(pathPart);
				}
			};

		while (path.hasNext())
		{
			std::visit(descend, currentPathPart);
			currentPathPart = std::move(path).getNext();
		}

		std::visit(
			[&current, &value](const auto& pathPart)
				{
					using PathPart = std::decay_t<decltype(pathPart)>;

					if constexpr (std::is_same_v<PathPart, std::string>)
					{
						if (!current->is_object() && !current->is_null())
						{
							throw ConfigParseException("Expected a JSON object for configuration property");
						}

						(*current)[pathPart] = value;
					}
					else
					{
						if (!current->is_array())
						{
							throw ConfigParseException("Expected a JSON array for configuration property");
						}

						current->at(pathPart) = value;
					}
			},
			currentPathPart);
	}
}
#pragma warning(pop)