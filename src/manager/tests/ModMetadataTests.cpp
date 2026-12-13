#include "manager/scan/ModMetadataReader.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

using wgrd::manager::ModMetadataReader;

namespace {
class TemporaryMod {
public:
	explicit TemporaryMod(const std::string_view label) {
		_path = std::filesystem::temp_directory_path() / "wgrd-tests" / label;

		std::error_code failure;
		std::filesystem::remove_all(_path, failure);
		std::filesystem::create_directories(_path, failure);
	}

	~TemporaryMod() {
		std::error_code failure;
		std::filesystem::remove_all(_path, failure);
	}

	[[nodiscard]] const std::filesystem::path& Value() const {
		return _path;
	}

private:
	std::filesystem::path _path;
};

nlohmann::json LayeredManifest(const std::uint32_t format = 1) {
    nlohmann::json manifest{
        {"delivery", "layered"},
        {"tier", "131595"},
        {"packs", nlohmann::json::array()},
        {"ndf", {
            {"format", format},
            {"mod_id", "layer"},
            {"baseline_pack", "Data/WarGame/PC/131544/NDF_Win.dat"},
            {"documents", nlohmann::json::array()}
        }}
    };
    if (format == 2) {
        manifest["baseline"] = {
            {"contractVersion", 1},
            {"gameRevision", "131544"},
            {"parents", nlohmann::json::array()},
            {"documents", nlohmann::json::array()}
        };
    }
    return manifest;
}

void WriteManifest(
    const std::filesystem::path& folder,
    const std::string& contents,
    const std::string_view name = "mod.json"
) {
    std::ofstream output(folder / name, std::ios::binary | std::ios::trunc);
	output << contents;
}
}

TEST_CASE("metadata reader parses a toolkit manifest") {
	const TemporaryMod mod("metadataread");

	WriteManifest(mod.Value(), R"({
  "name": "test_mod_7",
  "version": "1.0",
  "author": "BlackTea",
  "description": "adds units",
  "packs": ["131615/Data.dat", "131615/ZZ_1.dat"],
  "built_from_revision": "131544",
  "created_with": "WGRD Mod Toolkit"
})");

	const auto metadata = ModMetadataReader::Read(mod.Value());

	REQUIRE(metadata.present);
	REQUIRE(metadata.name == "test_mod_7");
	REQUIRE(metadata.version == "1.0");
	REQUIRE(metadata.author == "BlackTea");
	REQUIRE(metadata.description == "adds units");
	REQUIRE(metadata.builtFromRevision == "131544");
	REQUIRE(metadata.sourceRevision == wgrd::domain::GameBuild(131544));
	REQUIRE(metadata.packCount == 2);
}

TEST_CASE("Explicit revision pin precedence") {
	const TemporaryMod mod("revisionpin");
	SECTION("Numeric pin") {
		WriteManifest(mod.Value(), R"({"pin_revision":116084,"built_from_revision":"131544"})");
		REQUIRE(ModMetadataReader::Read(mod.Value()).sourceRevision == wgrd::domain::GameBuild(116084));
	}
	SECTION("Text pin") {
		WriteManifest(mod.Value(), R"({"pin_revision":"116084"})");
		REQUIRE(ModMetadataReader::Read(mod.Value()).sourceRevision == wgrd::domain::GameBuild(116084));
	}
	SECTION("No pin") {
		WriteManifest(mod.Value(), R"({"pin_revision":0,"built_from_revision":"131544"})");
		REQUIRE(ModMetadataReader::Read(mod.Value()).sourceRevision == wgrd::domain::GameBuild(131544));
	}
	SECTION("Invalid pin") {
		WriteManifest(mod.Value(), R"({"pin_revision":"invalid","built_from_revision":"116084"})");
		REQUIRE_FALSE(ModMetadataReader::Read(mod.Value()).sourceRevision.has_value());
	}
	SECTION("Overflowing pin") {
		WriteManifest(mod.Value(), R"({"pin_revision":4294967296})");
		REQUIRE_FALSE(ModMetadataReader::Read(mod.Value()).sourceRevision.has_value());
	}
	SECTION("Synthetic tier only") {
		WriteManifest(mod.Value(), R"({"tier":"131595"})");
		REQUIRE_FALSE(ModMetadataReader::Read(mod.Value()).sourceRevision.has_value());
	}
}

TEST_CASE("metadata reader reports absence without a manifest") {
	const TemporaryMod mod("metadataabsent");

	const auto metadata = ModMetadataReader::Read(mod.Value());

	REQUIRE_FALSE(metadata.present);
	REQUIRE_FALSE(metadata.sourceRevision.has_value());
	REQUIRE(metadata.packCount == 0);
}

TEST_CASE("metadata reader refuses malformed json") {
	const TemporaryMod mod("metadatabroken");

	WriteManifest(mod.Value(), "{ not json");

	REQUIRE_FALSE(ModMetadataReader::Read(mod.Value()).present);
}

TEST_CASE("metadata reader tolerates missing fields") {
	const TemporaryMod mod("metadatapartial");

	WriteManifest(mod.Value(), R"({"name": "bare"})");

	const auto metadata = ModMetadataReader::Read(mod.Value());

	REQUIRE(metadata.present);
	REQUIRE(metadata.name == "bare");
	REQUIRE(metadata.version.empty());
	REQUIRE(metadata.packCount == 0);
}

TEST_CASE("metadata reader clamps an overlong field") {
	const TemporaryMod mod("metadatalong");

	const std::string huge(ModMetadataReader::FIELD_LIMIT + 500, 'x');
	WriteManifest(mod.Value(), R"({"description": ")" + huge + R"("})");

	const auto metadata = ModMetadataReader::Read(mod.Value());

	REQUIRE(metadata.present);
	REQUIRE(metadata.description.size() == ModMetadataReader::FIELD_LIMIT);
}

TEST_CASE("Layered tier directory optional") {
    const TemporaryMod mod("layeredempty");
    WriteManifest(mod.Value(), LayeredManifest().dump());

    const auto metadata = ModMetadataReader::Read(mod.Value());
    REQUIRE(metadata.present);
    REQUIRE(metadata.delivery == wgrd::domain::ModDelivery::Layered);
    REQUIRE(metadata.packCount == 0);
    REQUIRE(metadata.tier == "131595");
    REQUIRE_FALSE(std::filesystem::exists(mod.Value() / metadata.tier));
}

TEST_CASE("Dependent format is recognized") {
    const TemporaryMod mod("layereddependent");
    auto manifest = LayeredManifest(2);
    manifest["resources"] = {{"format", 1}, {"entries", nlohmann::json::array()}};
    WriteManifest(mod.Value(), manifest.dump());

    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Layered);
}

TEST_CASE("Dependent baseline is required") {
    const TemporaryMod mod("layeredmissingbaseline");
    auto manifest = LayeredManifest(2);
    manifest.erase("baseline");
    WriteManifest(mod.Value(), manifest.dump());

    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);
}

TEST_CASE("Independent baseline is rejected") {
    const TemporaryMod mod("layeredunexpectedbaseline");
    auto manifest = LayeredManifest(2);
    manifest["ndf"]["format"] = 1;
    WriteManifest(mod.Value(), manifest.dump());

    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);
}

TEST_CASE("Resource contract requires dependency") {
    const TemporaryMod mod("layeredresources");
    auto manifest = LayeredManifest();
    manifest["resources"] = {{"format", 1}, {"entries", nlohmann::json::array()}};
    WriteManifest(mod.Value(), manifest.dump());
    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);

    manifest = LayeredManifest(2);
    manifest["resources"] = {{"format", 2}, {"entries", nlohmann::json::array()}};
    WriteManifest(mod.Value(), manifest.dump());
    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);
}

TEST_CASE("Layered inventory is required") {
    const TemporaryMod mod("layeredinventory");
    auto manifest = LayeredManifest();
    manifest.erase("packs");
    WriteManifest(mod.Value(), manifest.dump());

    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);
}

TEST_CASE("Layered tier rejects files") {
    const TemporaryMod mod("layeredtierfile");
    WriteManifest(mod.Value(), LayeredManifest().dump());
    {
        std::ofstream output(mod.Value() / "131595", std::ios::binary);
        output << "occupied";
    }

    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);
}

TEST_CASE("Append tiers require carriers") {
    const TemporaryMod mod("appendtier");
    std::filesystem::create_directories(mod.Value() / "empty");
    std::filesystem::create_directories(mod.Value() / "131595");
    WriteManifest(mod.Value(), R"({"delivery":"append"})");
    REQUIRE_FALSE(ModMetadataReader::Read(mod.Value()).appendsTier);
    {
        std::ofstream output(mod.Value() / "131595" / "NDF_Win.dat", std::ios::binary);
        output << "carrier";
    }

    const auto appended = ModMetadataReader::Read(mod.Value());
    REQUIRE(appended.delivery == wgrd::domain::ModDelivery::Current);
    REQUIRE(appended.appendsTier);

    WriteManifest(mod.Value(), R"({"delivery":"replace"})");
    REQUIRE_FALSE(ModMetadataReader::Read(mod.Value()).appendsTier);
}

TEST_CASE("Invalid layered headers rejected") {
    const TemporaryMod mod("layeredheaders");
    auto manifest = LayeredManifest();
    manifest["tier"] = "../131595";
    WriteManifest(mod.Value(), manifest.dump());
    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);

    manifest = LayeredManifest();
    manifest["ndf"]["format"] = 3;
    WriteManifest(mod.Value(), manifest.dump());
    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);

    manifest = LayeredManifest();
    manifest["ndf"]["format"] = 1.0;
    WriteManifest(mod.Value(), manifest.dump());
    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);

    manifest = LayeredManifest(2);
    manifest["baseline"]["contractVersion"] = 2;
    WriteManifest(mod.Value(), manifest.dump());
    REQUIRE(ModMetadataReader::Read(mod.Value()).delivery == wgrd::domain::ModDelivery::Unsupported);
}

TEST_CASE("Legacy metadata fallback supported") {
    const TemporaryMod mod("legacyfallback");
    WriteManifest(mod.Value(), R"({"name":"legacy","delivery":"append"})", "wrd_mod.json");

    const auto metadata = ModMetadataReader::Read(mod.Value());
    REQUIRE(metadata.present);
    REQUIRE(metadata.name == "legacy");
    REQUIRE(metadata.delivery == wgrd::domain::ModDelivery::Current);
}

TEST_CASE("Current metadata takes precedence") {
    const TemporaryMod mod("metadataprecedence");
    WriteManifest(mod.Value(), R"({"name":"legacy"})", "wrd_mod.json");
    WriteManifest(mod.Value(), R"({"name":"current"})");
    REQUIRE(ModMetadataReader::Read(mod.Value()).name == "current");

    WriteManifest(mod.Value(), "{ invalid");
    REQUIRE_FALSE(ModMetadataReader::Read(mod.Value()).present);
}

TEST_CASE("Legacy metadata rejects layers") {
    const TemporaryMod mod("legacylayers");
    WriteManifest(mod.Value(), LayeredManifest().dump(), "wrd_mod.json");

    const auto metadata = ModMetadataReader::Read(mod.Value());
    REQUIRE(metadata.present);
    REQUIRE(metadata.delivery == wgrd::domain::ModDelivery::Unsupported);
}
