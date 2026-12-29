#include "manager/environment/GameLocator.h"

#include <Windows.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <system_error>

namespace wgrd::manager {
namespace {
	constexpr std::string_view GAME_DIRECTORY_NAME = "Wargame Red Dragon";
	constexpr std::string_view MODS_DIRECTORY_NAME = "Mods";
	constexpr std::string_view ORDER_FILE_NAME = "load_order.txt";
	constexpr std::string_view GAME_EXECUTABLE_NAME = "WarGame3.exe";

	std::filesystem::path EpicManifests() {
		std::wstring directory(32768, L'\0');
		const DWORD length = GetEnvironmentVariableW(L"ProgramData", directory.data(), static_cast<DWORD>(directory.size()));
		if (length == 0 || length >= directory.size()) {
			return {};
		}
		directory.resize(length);
		return std::filesystem::path(directory) / "Epic" / "EpicGamesLauncher" / "Data" / "Manifests";
	}

	std::optional<std::filesystem::path> EpicRoot(const std::filesystem::path& manifest) {
		constexpr std::uintmax_t MAXIMUM_MANIFEST_BYTES = 4 * 1024 * 1024;
		std::error_code failure;
		const auto size = std::filesystem::file_size(manifest, failure);
		if (failure || !size || size > MAXIMUM_MANIFEST_BYTES) {
			return std::nullopt;
		}
		std::ifstream input(manifest, std::ios::binary);
		std::string bytes(static_cast<std::size_t>(size), '\0');
		if (!input.read(bytes.data(), static_cast<std::streamsize>(size))) {
			return std::nullopt;
		}
		const auto item = nlohmann::json::parse(bytes, nullptr, false);
		const auto location = item.find("InstallLocation");
		const auto launch = item.find("LaunchExecutable");
		const auto incomplete = item.find("bIsIncompleteInstall");
		if (location == item.end() || !location->is_string() || launch == item.end() || !launch->is_string()
			|| (incomplete != item.end() && *incomplete != false)) {
			return std::nullopt;
		}
		const auto& executable = launch->get_ref<const std::string&>();
		if (executable.size() != GAME_EXECUTABLE_NAME.size() || executable.contains('\0')
			|| _stricmp(executable.c_str(), GAME_EXECUTABLE_NAME.data()) != 0) {
			return std::nullopt;
		}
		const auto& directory = location->get_ref<const std::string&>();
		if (directory.empty() || directory.contains('\0') || directory.size() >= 32768) {
			return std::nullopt;
		}
		const std::filesystem::path root(std::u8string(directory.begin(), directory.end()));
		if (!root.is_absolute() || root.root_name().native().size() != 2) {
			return std::nullopt;
		}
		return root.lexically_normal();
	}

	std::optional<std::string> ReadRegistryString(const HKEY hive, const wchar_t* subKey, const wchar_t* valueName) {
		HKEY key = nullptr;
		if (RegOpenKeyExW(hive, subKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
			return std::nullopt;
		}

		wchar_t buffer[MAX_PATH]{};
		DWORD size = sizeof(buffer);
		DWORD type = 0;
		const LSTATUS status = RegQueryValueExW(
			key,
			valueName,
			nullptr,
			&type,
			reinterpret_cast<LPBYTE>(buffer),
			&size
		);

		RegCloseKey(key);

		if (status != ERROR_SUCCESS || type != REG_SZ) {
			return std::nullopt;
		}

		const std::wstring wide(buffer);
		return std::filesystem::path(wide).string();
	}

	std::vector<std::string> ExtractQuotedValues(const std::string& contents, const std::string_view key) {
		std::vector<std::string> values;

		const std::string needle = "\"" + std::string(key) + "\"";
		std::size_t cursor = 0;

		while ((cursor = contents.find(needle, cursor)) != std::string::npos) {
			cursor += needle.size();

			const std::size_t openingQuote = contents.find('"', cursor);
			if (openingQuote == std::string::npos) {
				break;
			}

			const std::size_t closingQuote = contents.find('"', openingQuote + 1);
			if (closingQuote == std::string::npos) {
				break;
			}

			values.push_back(contents.substr(openingQuote + 1, closingQuote - openingQuote - 1));
			cursor = closingQuote + 1;
		}

		return values;
	}

	std::string UnescapeBackslashes(const std::string& value) {
		std::string result;
		result.reserve(value.size());

		for (std::size_t index = 0; index < value.size(); ++index) {
			if (value[index] == '\\' && index + 1 < value.size() && value[index + 1] == '\\') {
				result.push_back('\\');
				++index;
				continue;
			}
			result.push_back(value[index]);
		}

		return result;
	}
}

std::optional<domain::GameInstallation> GameLocator::FromRoot(const std::filesystem::path& root) {
	std::error_code probe;

	if (!std::filesystem::is_regular_file(root / std::filesystem::path(GAME_EXECUTABLE_NAME), probe) || probe) {
		return std::nullopt;
	}

	const std::filesystem::path modsDirectory = root / std::filesystem::path(MODS_DIRECTORY_NAME);

	probe.clear();

	if (!std::filesystem::is_directory(modsDirectory, probe)) {
		probe.clear();
		std::filesystem::create_directories(modsDirectory, probe);

		if (probe || !std::filesystem::is_directory(modsDirectory, probe)) {
			return std::nullopt;
		}
	}

	domain::GameInstallation installation{
		root, modsDirectory, modsDirectory / std::filesystem::path(ORDER_FILE_NAME)
	};

	return installation;
}

std::optional<domain::GameInstallation> GameLocator::Resolve() {
	wchar_t buffer[MAX_PATH]{};
	const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
	if (length == 0 || length == MAX_PATH) {
		return std::nullopt;
	}

	const std::filesystem::path executable(buffer);

	return FromRoot(executable.parent_path());
}

std::vector<domain::GameInstallation> GameLocator::Detect() {
	const auto steamRoot = SteamRoot_();
	const auto libraries = steamRoot ? LibraryRoots_(*steamRoot) : std::vector<std::filesystem::path>{};
	return DetectUnder(libraries, EpicManifests());
}

std::vector<domain::GameInstallation> GameLocator::DetectUnder(
	const std::vector<std::filesystem::path>& steamLibraries,
	const std::filesystem::path& epicManifests
) {
	std::vector<domain::GameInstallation> found;
	const auto append = [&found](const std::filesystem::path& candidate) {
		const bool duplicate = std::ranges::any_of(found, [&candidate](const auto& installation) {
			std::error_code failure;
			return std::filesystem::equivalent(installation.root, candidate, failure) && !failure;
		});
		if (!duplicate) {
			if (const auto installation = FromRoot(candidate)) {
				found.push_back(*installation);
			}
		}
	};

	for (const auto& library : steamLibraries) {
		append(library / "steamapps" / "common" / GAME_DIRECTORY_NAME);
	}

	std::error_code failure;
	std::filesystem::directory_iterator entry(epicManifests, failure);
	const std::filesystem::directory_iterator end;
	for (; !failure && entry != end; entry.increment(failure)) {
		std::error_code probe;
		if (entry->path().extension() != L".item" || !entry->is_regular_file(probe) || probe) {
			continue;
		}
		if (const auto root = EpicRoot(entry->path())) {
			append(*root);
		}
	}
	return found;
}

std::optional<std::filesystem::path> GameLocator::SteamRoot() {
	return SteamRoot_();
}

std::optional<std::filesystem::path> GameLocator::SteamRoot_() {
	if (const std::optional<std::string> current =
			ReadRegistryString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath")) {
		return std::filesystem::path(*current);
	}

	if (const std::optional<std::string> machine =
			ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath")) {
		return std::filesystem::path(*machine);
	}

	return std::nullopt;
}

std::vector<std::filesystem::path> GameLocator::LibraryRoots_(const std::filesystem::path& steamRoot) {
	std::vector<std::filesystem::path> roots;
	roots.push_back(steamRoot);

	const std::filesystem::path manifest = steamRoot / "steamapps" / "libraryfolders.vdf";

	std::ifstream input(manifest, std::ios::binary);
	if (!input) {
		return roots;
	}

	const std::string contents(
		(std::istreambuf_iterator<char>(input)),
		std::istreambuf_iterator<char>()
	);

	for (const std::string& value : ExtractQuotedValues(contents, "path")) {
		roots.emplace_back(UnescapeBackslashes(value));
	}

	return roots;
}
}
