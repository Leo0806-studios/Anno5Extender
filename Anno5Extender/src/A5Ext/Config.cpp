#include <fstream>
#include "Config.h"
#include "Log.h"
#include "Module.h"
namespace A5Ext {
	namespace {
		std::pair<std::string, std::string>
			checked_ini_path(Config::InConfigPath path)
		{
			if (!path.hasNext())
				throw ConfigParseException(
					"INI path must contain a section and key");

			auto section = path.getCurrent();
			auto key = std::move(path).getNext();

			if (!std::holds_alternative<std::string>(section) ||
				!std::holds_alternative<std::string>(key) ||
				path.hasNext())
			{
				throw ConfigParseException(
					"INI path must contain exactly two string segments");
			}

			return {
				std::get<std::string>(section),
				std::get<std::string>(key)
			};
		}
	}

	Config::InConfigPath& A5Ext::Config::InConfigPath::operator/(const std::string& subPath)
	{
		path.emplace_back(subPath);
		return *this;
	}

	Config::InConfigPath& A5Ext::Config::InConfigPath::operator[](size_t pIndex)
	{
		path.emplace_back(pIndex);
		return *this;
	}

	std::variant<std::string, size_t> A5Ext::Config::InConfigPath::getCurrent() const
	{
		if (path.empty() || index >= path.size())
		{
			throw std::out_of_range("Cannot read an empty configuration path");
		}

		return path[index];
	}

	std::variant<std::string, size_t> A5Ext::Config::InConfigPath::getNext()&&
	{
		if (index + 1 >= path.size())
		{
			throw std::out_of_range("Configuration path has no next element");
		}

		return path[++index];
	}

	bool A5Ext::Config::InConfigPath::hasNext() const
	{
		return !path.empty() && index + 1 < path.size();
	}

	void A5Ext::Config::LoadConfigFromFile()
	{
		std::ifstream file(configPath);
		if (!file.is_open())
		{
			throw ConfigIOException("Failed to open config file: " + configPath.string());
		}
		try {
			switch (format) {
				case ConfigFormat::INI:
					configData = inih::INIReader(configPath.string());
					break;
				case ConfigFormat::JSON:
					configData = nlohmann::json::parse(file);
					break;
				case ConfigFormat::TOML:
					configData = toml::parse(file);
					break;
			}
		}
		catch (const std::exception& e) {
			throw ConfigParseException("Failed to parse config file: " + configPath.string() + " - " + e.what());
		}
	}

	void Config::SaveConfigToFile()
	{
		if (configPath.empty())
			throw ConfigIOException("Config path is empty");

		bool matching = false;
		switch (format) {
			case ConfigFormat::INI:
				matching =
					std::holds_alternative<inih::INIReader>(configData);
				break;
			case ConfigFormat::JSON:
				matching =
					std::holds_alternative<nlohmann::json>(configData);
				break;
			case ConfigFormat::TOML:
				matching =
					std::holds_alternative<toml::table>(configData);
				break;
			default:
				throw ConfigFormatMismatchException(
					"Unsupported config format");
		}

		if (!matching)
			throw ConfigFormatMismatchException(
				"Config data/format mismatch");

		std::ostringstream serialized;
		serialized.exceptions(std::ios::failbit | std::ios::badbit);

		switch (format) {
			case ConfigFormat::INI: {
				const auto& reader =
					std::get<inih::INIReader>(configData);

				// Matches the existing INIWriter representation.
				for (const auto& section : reader.Sections()) {
					serialized << '[' << section << "]\n";

					for (const auto& key : reader.Keys(section)) {
						serialized << key << '='
							<< reader.Get(section, key) << '\n';
					}
				}
				break;
			}
			case ConfigFormat::JSON:
				serialized
					<< std::get<nlohmann::json>(configData).dump(4);
				break;
			case ConfigFormat::TOML:
				serialized << toml::toml_formatter(
					std::get<toml::table>(configData));
				break;
			default:
				throw ConfigFormatMismatchException(
					"Unsupported config format");
		}

		const auto bytes = serialized.str();
		const auto maximum =
			(std::numeric_limits<std::streamsize>::max)();

		if (bytes.size() > static_cast<std::uintmax_t>(maximum))
			throw ConfigIOException(
				"Serialized config exceeds stream write limit");

		try {
			const auto parent = configPath.parent_path();
			if (!parent.empty())
				std::filesystem::create_directories(parent);
			std::ofstream file;
			file.exceptions(std::ios::failbit | std::ios::badbit);

			file.open(
				configPath,
				std::ios::binary | std::ios::out | std::ios::trunc);

			file.write(
				bytes.data(),
				static_cast<std::streamsize>(bytes.size()));

			file.flush();
			file.close();
		}
		catch (const std::ios_base::failure& error) {
			throw ConfigIOException(
				"Failed to write config: " +
				std::string(error.what()));
		}
	}

	std::string Config::GetStringFromJson(InConfigPath path) const
	{
		return GetJsonProperty<std::string>(std::move(path));
	}

	std::string Config::GetStringFromToml(InConfigPath path) const
	{
		const auto& root = std::get<toml::table>(configData);
		const toml::node* current = &root;
		auto currentPathPart = path.getCurrent();

		auto descend = [&current](const auto& pathPart)
			{
				using PathPart = std::decay_t<decltype(pathPart)>;

				if constexpr (std::is_same_v<PathPart, std::string>)
				{
					if (!current->is_table())
					{
						throw ConfigParseException("Expected a TOML table in configuration path");
					}

					current = current->as_table()->get(pathPart);
				}
				else
				{
					if (!current->is_array())
					{
						throw ConfigParseException("Expected a TOML array in configuration path");
					}

					current = current->as_array()->get(pathPart);
				}

				if (current == nullptr)
				{
					throw ConfigParseException("TOML configuration path not found");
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

		const auto* stringValue = current->as_string();
		if (stringValue == nullptr)
		{
			throw ConfigParseException("TOML configuration value is not a string");
		}

		return stringValue->get();
	}

	std::string Config::GetStringFromIni(InConfigPath path) const
	{
		const auto [section, key] = checked_ini_path(std::move(path));
		const auto& reader = std::get<inih::INIReader>(configData);

		try {
			return reader.Get(section, key);
		}
		catch (const std::runtime_error& error) {
			throw ConfigParseException(
				"INI configuration path not found: " +
				std::string(error.what()));
		}
	}
	void Config::SetStringInJson(InConfigPath path, const std::string& value)
	{
		SetJsonProperty(std::move(path), value);
	}

	void Config::SetStringInToml(InConfigPath  path, const std::string& value)
	{
		auto& root = std::get<toml::table>(configData);
		toml::node* current = &root;
		auto currentPathPart = path.getCurrent();

		auto descend = [&current](const auto& pathPart)
			{
				using PathPart = std::decay_t<decltype(pathPart)>;

				if constexpr (std::is_same_v<PathPart, std::string>)
				{
					if (!current->is_table())
					{
						throw ConfigParseException("Expected a TOML table in configuration path");
					}

					current = current->as_table()->get(pathPart);
				}
				else
				{
					if (!current->is_array())
					{
						throw ConfigParseException("Expected a TOML array in configuration path");
					}

					current = current->as_array()->get(pathPart);
				}

				if (current == nullptr)
				{
					throw ConfigParseException("TOML configuration path not found");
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
					if (!current->is_table())
					{
						throw ConfigParseException("Expected a TOML table for configuration property");
					}

					current->as_table()->insert_or_assign(pathPart, value);
				}
				else
				{
					if (!current->is_array())
					{
						throw ConfigParseException("Expected a TOML array for configuration property");
					}

					auto* element = current->as_array()->get(pathPart);
					if (element == nullptr || element->as_string() == nullptr)
					{
						throw ConfigParseException("TOML configuration value is not a string");
					}

					*element->as_string() = value;
				}
			},
			currentPathPart);
	}

	void Config::SetStringInIni(
	InConfigPath path,
	const std::string& value)
	{
		const auto [section, key] = checked_ini_path(std::move(path));
		auto& reader = std::get<inih::INIReader>(configData);

		const auto sections = reader.Sections();
		if (sections.find(section) == sections.end()) {
			reader.InsertEntry(section, key, value);
			return;
		}

		const auto entries = reader.Get(section);
		if (entries.find(key) == entries.end())
			reader.InsertEntry(section, key, value);
		else
			reader.UpdateEntry(section, key, value);
	}
	Config::Config(
		std::string name,
		ConfigFormat format,
		std::string SubDirectory)
		: format(format)
	{
		switch (format) {
			case ConfigFormat::INI:
				configData.emplace<inih::INIReader>();
				break;
			case ConfigFormat::JSON:
				configData.emplace<nlohmann::json>(
					nlohmann::json::object());
				break;
			case ConfigFormat::TOML:
				configData.emplace<toml::table>();
				break;
			default:
				throw ConfigFormatMismatchException(
					"Unsupported config format");
		}

		auto directory =
			Module::GetInstance().GetFilePath().parent_path()
			/ Module::ExtenderDirName / "config";
		if (!SubDirectory.empty())
			directory /= SubDirectory;

		configPath = directory / name;
		switch (format) {
			case ConfigFormat::INI:
				configPath.replace_extension(".ini");
				break;
			case ConfigFormat::JSON:
				configPath.replace_extension(".json");
				break;
			case ConfigFormat::TOML:
				configPath.replace_extension(".toml");
				break;
		}
	}

	A5Ext::Config::Config(ConfigFormat format, std::filesystem::path path) : format(format), configPath(std::move(path))
	{
	}

	Config::Config(Config&& other) noexcept :
		configData(std::move(other.configData)),
		writeOnDestruction(std::exchange(other.writeOnDestruction, false)),
		format(other.format),
		configPath(std::move(other.configPath))
	{}

	Config& A5Ext::Config::operator=(Config&& other) noexcept
	{
		if (this != &other)
		{
			this->configPath = std::move(other.configPath);
			this->format = other.format;
			this->configData = std::move(other.configData);
			this->writeOnDestruction = std::exchange(other.writeOnDestruction, false);
		}
		return *this;
	}

	A5Ext::Config::~Config()
	{

		if (writeOnDestruction)
		{
			try {

				SaveConfigToFile();
			}
			catch (std::exception& e) {
				Logger::GlobalLog("Failed to save config on destruction: " + std::string(e.what()));
			}
		}

	}

	std::string A5Ext::Config::GetString(InConfigPath path) const
	{
		switch (format) {
			case ConfigFormat::INI:
				return GetStringFromIni(path);
			case ConfigFormat::JSON:
				return GetStringFromJson(path);
			case ConfigFormat::TOML:
				return GetStringFromToml(path);
			default:
				throw ConfigFormatMismatchException("Unsupported config format");
		}
	}

	void A5Ext::Config::SetString(InConfigPath path, const std::string& value)
	{
		switch (format)
		{
			case ConfigFormat::INI:
				SetStringInIni(std::move(path), value);
				break;
			case ConfigFormat::JSON:
				SetStringInJson(std::move(path), value);
				break;
			case ConfigFormat::TOML:
				SetStringInToml(std::move(path), value);
				break;
			default:
				throw ConfigFormatMismatchException("Unsupported config format");
		}
	}



	AnnoDll void Config::CreateWithDefaultData(const std::variant<nlohmann::json, toml::table, inih::INIReader>& defaultData)
	{
		Logger::GlobalLog("Creating config file with default data: " + configPath.string());
		if (std::holds_alternative<nlohmann::json>(defaultData) && format != ConfigFormat::JSON)
		{
			throw ConfigFormatMismatchException("Default data format does not match configuration format");
		}
		else if (std::holds_alternative<toml::table>(defaultData) && format != ConfigFormat::TOML)
		{
			throw ConfigFormatMismatchException("Default data format does not match configuration format");
		}
		else if (std::holds_alternative<inih::INIReader>(defaultData) && format != ConfigFormat::INI)
		{
			throw ConfigFormatMismatchException("Default data format does not match configuration format");
		}
		configData = defaultData;
		SaveConfigToFile();
		
	}

	void A5Ext::Config::ExplicitReadConfig()
	{
		this->LoadConfigFromFile();
	}

	void A5Ext::Config::ExplicitWriteConfig()
	{
		this->SaveConfigToFile();
	}

	bool A5Ext::Config::TogleWriteOnDestruction()
	{
		return std::exchange(writeOnDestruction, !writeOnDestruction);
	}

}