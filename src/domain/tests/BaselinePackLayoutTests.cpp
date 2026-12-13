#include "domain/rules/BaselinePackLayout.h"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <system_error>

using wgrd::domain::BaselinePackLayout;

namespace {
class RevisionFixture {
public:
	RevisionFixture() {
		std::error_code failure;
		std::filesystem::remove_all(_root, failure);
	}
	~RevisionFixture() {
		std::error_code failure;
		std::filesystem::remove_all(_root, failure);
	}
	const std::filesystem::path& Root() const {
		return _root;
	}
	void Carrier(const std::filesystem::path& relative) {
		const auto folder = BaselinePackLayout::PackRoot(_root) / relative;
		std::filesystem::create_directories(folder);
		std::ofstream output(folder / "NDF_Win.dat");
		output << "carrier";
		REQUIRE(output.good());
	}
private:
	const std::filesystem::path _root = std::filesystem::temp_directory_path() / "wgrd-tests" / "stockrevision";
};
}

TEST_CASE("Current revision uses stock carriers") {
	RevisionFixture fixture;
	REQUIRE_FALSE(BaselinePackLayout::CurrentRevision(fixture.Root()).has_value());
	fixture.Carrier("116084");
	fixture.Carrier("131544");
	fixture.Carrier("notnumeric");
	fixture.Carrier("116084/999999");
	std::filesystem::create_directories(BaselinePackLayout::PackRoot(fixture.Root()) / "999998");
	REQUIRE(BaselinePackLayout::CurrentRevision(fixture.Root()) == wgrd::domain::GameBuild(131544));
}

TEST_CASE("pack root sits under Data WarGame PC") {
	const std::filesystem::path root = BaselinePackLayout::PackRoot("C:/Games/WGRD");

	REQUIRE(root == std::filesystem::path("C:/Games/WGRD") / "Data/WarGame/PC");
}

TEST_CASE("counterpart mirrors the payload path under the pack root") {
	const std::filesystem::path counterpart = BaselinePackLayout::CounterpartFor(
		"C:/Games/WGRD",
		"116084/130278/ZZ_1.dat"
	);

	REQUIRE(counterpart == std::filesystem::path("C:/Games/WGRD/Data/WarGame/PC/116084/130278/ZZ_1.dat"));
}
