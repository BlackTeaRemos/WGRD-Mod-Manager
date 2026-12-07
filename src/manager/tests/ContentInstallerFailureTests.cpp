#include "manager/hash/Blake3Hasher.h"
#include "manager/install/ContentInstaller.h"
#include "manager/io/MappedFile.h"
#include "../../../tests/support/TemporaryTree.h"

#include "domain/interfaces/content/IChunkSource.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
class UnavailableSource final : public wgrd::domain::IChunkSource {
public:
	~UnavailableSource() override = default;
	std::expected<std::vector<std::byte>, wgrd::domain::ChunkFetchError> Fetch(
		const wgrd::domain::ChunkDigest&, std::uint32_t
	) override {
		return std::unexpected(wgrd::domain::ChunkFetchError::Unavailable);
	}
};
}

TEST_CASE("T11 failed staging preserves target") {
	const auto digest = wgrd::domain::ChunkDigest::FromHex(std::string(64, 'a'));
	REQUIRE(digest.has_value());
	const auto root = std::filesystem::temp_directory_path() / "wgrd-t11-owned";
	std::error_code failure;
	std::filesystem::remove_all(root, failure);
	std::filesystem::create_directories(root, failure);
	const auto target = root / "pack.dat";
	{
		std::ofstream output(target, std::ios::binary | std::ios::trunc);
		output << "original";
	}
	const wgrd::domain::ChunkPlacement placement{*digest, 0, 4, wgrd::domain::ChunkSourceKind::Remote, {}, 0};
	const wgrd::domain::InstallPlan plan({wgrd::domain::FilePlan{"pack.dat", 4, {placement}}}, {});
	wgrd::manager::Blake3Hasher hasher;
	wgrd::manager::ContentInstaller installer(hasher);
	UnavailableSource source;

	const auto result = installer.Apply(plan, root, source);

	REQUIRE_FALSE(result.has_value());
	REQUIRE(result.error() == wgrd::manager::InstallError::RemoteChunkUnavailable);
	std::ifstream input(target, std::ios::binary);
	const std::string contents((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	REQUIRE(contents == "original");
	std::filesystem::remove_all(root, failure);
}

TEST_CASE("Failed removals remain retryable") {
	const auto root = std::filesystem::temp_directory_path() / "wgrd-removal-owned";
	const auto obsolete = root / "obsolete.dat";
	std::error_code failure;
	std::filesystem::remove_all(root, failure);
	std::filesystem::create_directories(obsolete, failure);
	REQUIRE_FALSE(failure);
	{
		std::ofstream output(obsolete / "held", std::ios::binary);
		output << "held";
	}

	const wgrd::domain::InstallPlan plan({}, {"obsolete.dat"});
	wgrd::manager::Blake3Hasher hasher;
	const wgrd::manager::ContentInstaller installer(hasher);
	UnavailableSource source;

	const auto refused = installer.Apply(plan, root, source);
	REQUIRE_FALSE(refused.has_value());
	REQUIRE(refused.error() == wgrd::manager::InstallError::RemovalFailed);
	REQUIRE(std::filesystem::exists(obsolete / "held"));

	REQUIRE(std::filesystem::remove(obsolete / "held"));
	const auto retried = installer.Apply(plan, root, source);
	REQUIRE(retried.has_value());
	REQUIRE(retried->filesRemoved == 1);
	REQUIRE_FALSE(std::filesystem::exists(obsolete));

	const auto absent = installer.Apply(plan, root, source);
	REQUIRE(absent.has_value());
	REQUIRE(absent->filesRemoved == 0);
	std::filesystem::remove_all(root, failure);
}

TEST_CASE("Placed corruption preserves originals") {
	const wgrd::tests::TemporaryTree tree("placed-integrity");
	const std::string suffix(wgrd::manager::ContentInstaller::STAGING_SUFFIX);
	tree.WriteFile("first.dat", 4, 10);
	tree.WriteFile("second.dat", 4, 20);
	tree.WriteFile("first.dat" + suffix, 4, 1);
	tree.WriteFile("second.dat" + suffix, 4, 2);
	const wgrd::manager::Blake3Hasher hasher;
	const auto hashFile = [&hasher](const std::filesystem::path& file) {
		const auto mapped = wgrd::manager::MappedFile::Open(file);
		REQUIRE(mapped.has_value());
		return hasher.Hash(mapped->Data());
	};
	const auto firstOriginal = hashFile(tree.Root() / "first.dat");
	const auto secondOriginal = hashFile(tree.Root() / "second.dat");
	const auto firstStaged = hashFile(tree.Root() / ("first.dat" + suffix));
	REQUIRE(firstStaged != firstOriginal);
	REQUIRE(hashFile(tree.Root() / ("second.dat" + suffix)) != secondOriginal);
	const wgrd::domain::ChunkPlacement first{
		firstStaged, 0, 4, wgrd::domain::ChunkSourceKind::Remote, {}, 0
	};
	wgrd::domain::ChunkPlacement second{
		secondOriginal, 0, 4, wgrd::domain::ChunkSourceKind::Remote, {}, 0
	};
	auto expected = wgrd::manager::InstallError::RemoteChunkCorrupt;

	SECTION("Already placed remote bytes") {
		second.source = wgrd::domain::ChunkSourceKind::Remote;
	}

	SECTION("Same offset held bytes") {
		second.source = wgrd::domain::ChunkSourceKind::Held;
		second.heldFile = tree.Root() / "second.dat";
		second.heldOffset = second.targetOffset;
		expected = wgrd::manager::InstallError::HeldChunkCorrupt;
	}

	const wgrd::domain::InstallPlan plan({
		{"first.dat", 4, {first}}, {"second.dat", 4, {second}}
	}, {});
	const wgrd::manager::ContentInstaller installer(hasher);
	UnavailableSource source;
	const auto refused = installer.ApplyPlaced(plan, tree.Root(), source);

	REQUIRE_FALSE(refused.has_value());
	REQUIRE(refused.error() == expected);
	REQUIRE(hashFile(tree.Root() / "first.dat") == firstOriginal);
	REQUIRE(hashFile(tree.Root() / "second.dat") == secondOriginal);
	REQUIRE(std::filesystem::exists(tree.Root() / ("first.dat" + suffix)));
	REQUIRE(std::filesystem::exists(tree.Root() / ("second.dat" + suffix)));
}

TEST_CASE("Placed empty files accepted") {
	const wgrd::tests::TemporaryTree tree("placed-empty");
	tree.WriteFile("empty.dat", 4, 3);
	tree.WriteFile("untouched.dat", 8, 5);
	const wgrd::domain::InstallPlan plan({{"empty.dat", 0, {}}}, {});
	const wgrd::manager::Blake3Hasher hasher;
	const wgrd::manager::ContentInstaller installer(hasher);
	UnavailableSource source;

	const auto installed = installer.ApplyPlaced(plan, tree.Root(), source);

	REQUIRE(installed.has_value());
	REQUIRE(installed->filesWritten == 1);
	REQUIRE(std::filesystem::file_size(tree.Root() / "empty.dat") == 0);
	REQUIRE(std::filesystem::file_size(tree.Root() / "untouched.dat") == 8);
}
