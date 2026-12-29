#include "manager/environment/GameLocator.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

using wgrd::manager::GameLocator;

namespace {
constexpr std::string_view GAME_EXECUTABLE = "WarGame3.exe";

class TemporaryRoot {
public:
	explicit TemporaryRoot(const std::string_view label) {
		_path = std::filesystem::temp_directory_path() / "wgrd-tests" / label;

		std::error_code failure;
		std::filesystem::remove_all(_path, failure);
		std::filesystem::create_directories(_path, failure);
	}

	~TemporaryRoot() {
		std::error_code failure;
		std::filesystem::remove_all(_path, failure);
	}

	[[nodiscard]] const std::filesystem::path& Value() const {
		return _path;
	}

private:
	std::filesystem::path _path;
};

std::string ManifestDirectory(const std::filesystem::path& path) {
	const auto bytes = path.u8string();
	return std::string(bytes.begin(), bytes.end());
}

void PlaceExecutable(const std::filesystem::path& root) {
	std::ofstream output(root / std::string(GAME_EXECUTABLE), std::ios::binary | std::ios::trunc);
	output << "MZ";
}
}

TEST_CASE("locator creates the mods folder when the game executable is present") {
	const TemporaryRoot root("locatorcreate");

	PlaceExecutable(root.Value());

	REQUIRE_FALSE(std::filesystem::exists(root.Value() / "Mods"));

	const auto installation = GameLocator::FromRoot(root.Value());

	REQUIRE(installation.has_value());
	REQUIRE(std::filesystem::is_directory(root.Value() / "Mods"));
	REQUIRE(installation->modsDirectory == root.Value() / "Mods");
	REQUIRE(installation->orderFile == root.Value() / "Mods" / "load_order.txt");
}

TEST_CASE("locator keeps an existing mods folder untouched") {
	const TemporaryRoot root("locatorkeep");

	PlaceExecutable(root.Value());

	std::error_code failure;
	std::filesystem::create_directories(root.Value() / "Mods" / "existing_mod", failure);

	const auto installation = GameLocator::FromRoot(root.Value());

	REQUIRE(installation.has_value());
	REQUIRE(std::filesystem::is_directory(root.Value() / "Mods" / "existing_mod"));
}

TEST_CASE("locator refuses a folder without the game executable") {
	const TemporaryRoot root("locatorbare");

	std::error_code failure;
	std::filesystem::create_directories(root.Value() / "Mods", failure);

	REQUIRE_FALSE(GameLocator::FromRoot(root.Value()).has_value());
}

TEST_CASE("locator refuses a folder holding only a directory named like the executable") {
	const TemporaryRoot root("locatordirectory");

	std::error_code failure;
	std::filesystem::create_directories(root.Value() / std::string(GAME_EXECUTABLE), failure);

	REQUIRE_FALSE(GameLocator::FromRoot(root.Value()).has_value());
}

TEST_CASE("Epic without Steam") {
	const TemporaryRoot root("locatorepic");
	const auto game = root.Value() / L"Game \u03a9";
	std::filesystem::create_directories(game);
	PlaceExecutable(game);

	const nlohmann::json manifest{
		{"InstallLocation", ManifestDirectory(game)},
		{"LaunchExecutable", "Wargame3.exe"},
		{"bIsIncompleteInstall", false}
	};
	std::ofstream(root.Value() / "first.item") << manifest;
	std::ofstream(root.Value() / "second.item") << manifest;
	std::ofstream(root.Value() / "broken.item") << "{";

	const auto detected = GameLocator::DetectUnder({}, root.Value());
	REQUIRE(detected.size() == 1);
	REQUIRE(detected.front().root == game);
	REQUIRE(detected.front().orderFile == game / "Mods" / "load_order.txt");
}

TEST_CASE("Steam remains first") {
	const TemporaryRoot root("locatorboth");
	const auto steam = root.Value() / "steamapps" / "common" / "Wargame Red Dragon";
	std::filesystem::create_directories(steam);
	PlaceExecutable(steam);
	PlaceExecutable(root.Value());

	nlohmann::json manifest{
		{"InstallLocation", ManifestDirectory(root.Value())},
		{"LaunchExecutable", "WarGame3.exe"}
	};
	std::ofstream(root.Value() / "game.item") << manifest;
	const auto detected = GameLocator::DetectUnder({root.Value(), root.Value()}, root.Value());
	REQUIRE(detected.size() == 2);
	REQUIRE(detected.front().root == steam);
	REQUIRE(detected.back().root == root.Value());
}

TEST_CASE("Ignore invalid manifests") {
	const TemporaryRoot root("locatorinvalid");
	PlaceExecutable(root.Value());
	nlohmann::json manifest{
		{"InstallLocation", ManifestDirectory(root.Value())},
		{"LaunchExecutable", "WarGame3.exe"},
		{"bIsIncompleteInstall", true}
	};
	std::ofstream(root.Value() / "incomplete.item") << manifest;
	manifest["bIsIncompleteInstall"] = false;
	manifest["LaunchExecutable"] = "Another.exe";
	std::ofstream(root.Value() / "another.item") << manifest;
	manifest["LaunchExecutable"] = "WarGame3.exe";
	manifest["InstallLocation"] = ".";
	std::ofstream(root.Value() / "relative.item") << manifest;
	std::ofstream(root.Value() / "invalid.item") << "[";
	REQUIRE(GameLocator::DetectUnder({}, root.Value()).empty());
	REQUIRE_FALSE(std::filesystem::exists(root.Value() / "Mods"));
}
