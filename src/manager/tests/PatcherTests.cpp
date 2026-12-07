#include "manager/patcher/Installer.h"
#include "manager/patcher/Marker.h"
#include "manager/patcher/RuntimeVersion.h"
#include "manager/update/GitHubReleaseSource.h"

#include <catch2/catch_test_macros.hpp>

#include <Windows.h>

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

using wgrd::manager::GitHubReleaseSource;
using wgrd::manager::PatcherInstaller;
using wgrd::manager::PatcherInstallError;
using wgrd::manager::PatcherMarker;
using wgrd::manager::PatcherRuntimeVersion;
using wgrd::manager::ReleaseLookupError;

namespace {
class TemporaryTree {
public:
	explicit TemporaryTree(const std::string_view label) {
		_path = std::filesystem::temp_directory_path() / "wgrd-tests" / label;

		std::error_code failure;
		std::filesystem::remove_all(_path, failure);
		std::filesystem::create_directories(_path, failure);
	}

	~TemporaryTree() {
		std::error_code failure;
		std::filesystem::remove_all(_path, failure);
	}

	[[nodiscard]] const std::filesystem::path& Value() const {
		return _path;
	}

private:
	std::filesystem::path _path;
};

void WriteFile(const std::filesystem::path& path, const std::string& contents) {
	std::error_code failure;
	std::filesystem::create_directories(path.parent_path(), failure);

	std::ofstream output(path, std::ios::binary | std::ios::trunc);
	output << contents;
}


std::string ProxyImage(const bool complete = true, const WORD machine = IMAGE_FILE_MACHINE_I386) {
    constexpr std::array<std::string_view, 7> EXPORT_NAMES = {
        "WrgInProcessNdfRuntimeV1",
        "WrgNdfResolveDocumentV1",
        "WrgNdfReleaseBufferV1",
        "WrgNdfReadDocumentV1",
        "WrgNdfPlanAdmissionV1",
        "WrgNdfInstallNativeHooksV1",
        "WrgNdfSelectLoadDocumentV1"
    };
    std::string image(2048, '\0');
    const auto write = [&image](const std::size_t offset, const auto& value) {
        std::memcpy(image.data() + offset, &value, sizeof(value));
    };

    IMAGE_DOS_HEADER dos{};
    dos.e_magic = IMAGE_DOS_SIGNATURE;
    dos.e_lfanew = 128;
    write(0, dos);

    const DWORD signature = IMAGE_NT_SIGNATURE;
    write(128, signature);

    IMAGE_FILE_HEADER file{};
    file.Machine = machine;
    file.NumberOfSections = 1;
    file.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER32);
    file.Characteristics = IMAGE_FILE_EXECUTABLE_IMAGE | IMAGE_FILE_DLL;
    write(132, file);

    IMAGE_OPTIONAL_HEADER32 optional{};
    optional.Magic = IMAGE_NT_OPTIONAL_HDR32_MAGIC;
    optional.NumberOfRvaAndSizes = IMAGE_NUMBEROF_DIRECTORY_ENTRIES;
    optional.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT] = {4096, sizeof(IMAGE_EXPORT_DIRECTORY)};
    write(152, optional);

    IMAGE_SECTION_HEADER section{};
    section.VirtualAddress = 4096;
    section.SizeOfRawData = 1536;
    section.PointerToRawData = 512;
    write(152 + sizeof(IMAGE_OPTIONAL_HEADER32), section);

    IMAGE_EXPORT_DIRECTORY exports{};
    exports.NumberOfNames = static_cast<DWORD>(EXPORT_NAMES.size() - (complete ? 0 : 1));
    exports.NumberOfFunctions = exports.NumberOfNames;
    exports.AddressOfFunctions = 4160;
    exports.AddressOfNames = 4224;
    exports.AddressOfNameOrdinals = 4288;
    write(512, exports);

    std::size_t cursor = 768;
    for (std::size_t index = 0; index < exports.NumberOfNames; ++index) {
        const DWORD rva = static_cast<DWORD>(cursor + 4096 - 512);
        write(640 + index * sizeof(DWORD), rva);
        write(704 + index * sizeof(WORD), static_cast<WORD>(index));
        write(576 + index * sizeof(DWORD), DWORD{5504});
        std::memcpy(image.data() + cursor, EXPORT_NAMES[index].data(), EXPORT_NAMES[index].size());
        cursor += EXPORT_NAMES[index].size() + 1;
    }

    image[1920] = static_cast<char>(0xC3);
    return image;
}

constexpr std::string_view PATCHER_RELEASE = R"({
  "tag_name": "v2.0.0",
  "assets": [
    {"name": "install.bat", "browser_download_url": "https://github.com/BlackTeaRemos/WRG-Patcher/releases/download/v2.0.0/install.bat", "size": 1839},
    {"name": "version.dll", "browser_download_url": "https://github.com/BlackTeaRemos/WRG-Patcher/releases/download/v2.0.0/version.dll", "size": 433152}
  ]
})";
}

TEST_CASE("release parser selects the asset it was asked for") {
	const auto proxy = GitHubReleaseSource::ParseRelease(PATCHER_RELEASE, "version.dll");

	REQUIRE(proxy.has_value());
	REQUIRE(proxy->tag == "v2.0.0");
	REQUIRE(proxy->assetBytes == 433152);
	REQUIRE(proxy->assetUrl == "https://github.com/BlackTeaRemos/WRG-Patcher/releases/download/v2.0.0/version.dll");

	const auto script = GitHubReleaseSource::ParseRelease(PATCHER_RELEASE, "install.bat");

	REQUIRE(script.has_value());
	REQUIRE(script->assetBytes == 1839);

	const auto absent = GitHubReleaseSource::ParseRelease(PATCHER_RELEASE, "wgrd-mod-manager.exe");

	REQUIRE_FALSE(absent.has_value());
	REQUIRE(absent.error() == ReleaseLookupError::AssetMissing);
}

TEST_CASE("installer refuses a folder without the game executable") {
	const TemporaryTree tree("patchernogame");

	WriteFile(tree.Value() / "staged.dll", "MZproxy");

	const auto installed = PatcherInstaller::Install(tree.Value(), tree.Value() / "staged.dll");

	REQUIRE_FALSE(installed.has_value());
	REQUIRE(installed.error() == PatcherInstallError::GameMissing);
}

TEST_CASE("installer refuses a missing or empty proxy") {
	const TemporaryTree tree("patchernoproxy");

	WriteFile(tree.Value() / "WarGame3.exe", "MZgame");

	const auto missing = PatcherInstaller::Install(tree.Value(), tree.Value() / "absent.dll");

	REQUIRE_FALSE(missing.has_value());
	REQUIRE(missing.error() == PatcherInstallError::StagedMissing);

	WriteFile(tree.Value() / "empty.dll", "");

	const auto empty = PatcherInstaller::Install(tree.Value(), tree.Value() / "empty.dll");

	REQUIRE_FALSE(empty.has_value());
	REQUIRE(empty.error() == PatcherInstallError::StagedEmpty);
}

TEST_CASE("installer stages current runtime") {
	const TemporaryTree tree("patcherinstall");

	WriteFile(tree.Value() / "WarGame3.exe", "MZgame");
	const std::string stagedImage = ProxyImage();
	WriteFile(tree.Value() / "staged.dll", stagedImage);

	REQUIRE_FALSE(PatcherInstaller::Installed(tree.Value()));

	const auto installed = PatcherInstaller::Install(tree.Value(), tree.Value() / "staged.dll");

	REQUIRE(installed.has_value());
	REQUIRE(PatcherInstaller::Installed(tree.Value()));
	REQUIRE(PatcherInstaller::LayeredInstalled(tree.Value()));
	REQUIRE(std::filesystem::is_regular_file(tree.Value() / "version_real.dll"));
	REQUIRE(std::filesystem::is_directory(tree.Value() / "mods"));

	std::ifstream proxy(tree.Value() / "version.dll", std::ios::binary);
	const std::string contents(
		(std::istreambuf_iterator<char>(proxy)),
		std::istreambuf_iterator<char>()
	);

	REQUIRE(contents == stagedImage);
}

TEST_CASE("system library prefers the thirty two bit copy") {
	const std::filesystem::path system = PatcherInstaller::SystemLibrary();

	REQUIRE_FALSE(system.empty());
	REQUIRE(system.filename().string() == "version.dll");
	REQUIRE(system.parent_path().filename().string() == "SysWOW64");
}

TEST_CASE("runtime stamp is read from the mods folder") {
	const TemporaryTree tree("patcherstamp");

	REQUIRE(PatcherRuntimeVersion::Read(tree.Value()).empty());

	WriteFile(tree.Value() / "patcher_version.txt", "1ca4400-6f9dca58\r\n");

	REQUIRE(PatcherRuntimeVersion::Read(tree.Value()) == "1ca4400-6f9dca58");
}

TEST_CASE("runtime stamp refuses binary or oversized content") {
	const TemporaryTree tree("patcherstampbad");

	WriteFile(tree.Value() / "patcher_version.txt", std::string("\x01\x02\x03", 3));
	REQUIRE(PatcherRuntimeVersion::Read(tree.Value()).empty());

	WriteFile(
		tree.Value() / "patcher_version.txt",
		std::string(PatcherRuntimeVersion::LENGTH_LIMIT + 1, 'x')
	);
	REQUIRE(PatcherRuntimeVersion::Read(tree.Value()).empty());
}

TEST_CASE("marker round trips the installed tag") {
	const TemporaryTree tree("patchermarker");

	const PatcherMarker marker(tree.Value());

	REQUIRE(marker.Read().empty());
	REQUIRE(marker.Write("v2.0.0"));
	REQUIRE(marker.Read() == "v2.0.0");

	REQUIRE_FALSE(marker.Write(""));
	REQUIRE_FALSE(marker.Write(std::string(PatcherMarker::TAG_LIMIT + 1, 'x')));
	REQUIRE(marker.Read() == "v2.0.0");
}

TEST_CASE("first install requires runtime") {
    const TemporaryTree tree("patcherinvalid");
    WriteFile(tree.Value() / "WarGame3.exe", "MZgame");

    std::string stagedImage;
    SECTION("invalid image") {
        stagedImage = "MZproxy";
    }
    SECTION("incomplete runtime") {
        stagedImage = ProxyImage(false);
    }
    SECTION("wrong architecture") {
        stagedImage = ProxyImage(true, IMAGE_FILE_MACHINE_AMD64);
    }
    SECTION("missing export target") {
        stagedImage = ProxyImage();
        const DWORD missing = 0;
        std::memcpy(stagedImage.data() + 576, &missing, sizeof(missing));
    }
    SECTION("invalid export ordinal") {
        stagedImage = ProxyImage();
        const WORD ordinal = 7;
        std::memcpy(stagedImage.data() + 704, &ordinal, sizeof(ordinal));
    }
    WriteFile(tree.Value() / "staged.dll", stagedImage);

    const auto installed = PatcherInstaller::Install(tree.Value(), tree.Value() / "staged.dll");

    REQUIRE_FALSE(installed.has_value());
    REQUIRE(installed.error() == PatcherInstallError::LayeredProxyRequired);
    REQUIRE_FALSE(PatcherInstaller::Installed(tree.Value()));
    REQUIRE_FALSE(std::filesystem::exists(tree.Value() / "version_real.dll"));
}

TEST_CASE("rejection preserves installed runtime") {
    const TemporaryTree tree("patcherpreserve");
    WriteFile(tree.Value() / "WarGame3.exe", "MZgame");
    const std::string current = ProxyImage();
    WriteFile(tree.Value() / "version.dll", current);
    WriteFile(tree.Value() / "staged.dll", ProxyImage(false));

    const auto installed = PatcherInstaller::Install(tree.Value(), tree.Value() / "staged.dll");

    REQUIRE_FALSE(installed.has_value());
    REQUIRE(installed.error() == PatcherInstallError::LayeredProxyRequired);
    REQUIRE(PatcherInstaller::LayeredInstalled(tree.Value()));

    std::ifstream proxy(tree.Value() / "version.dll", std::ios::binary);
    const std::string retained((std::istreambuf_iterator<char>(proxy)), std::istreambuf_iterator<char>());
    REQUIRE(retained == current);
}
