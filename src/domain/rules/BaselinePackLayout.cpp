#include "domain/rules/BaselinePackLayout.h"

#include <system_error>

namespace wgrd::domain {
std::filesystem::path BaselinePackLayout::PackRoot(const std::filesystem::path& gameRoot) {
	return gameRoot / std::filesystem::path(PACK_ROOT);
}

std::optional<GameBuild> BaselinePackLayout::CurrentRevision(const std::filesystem::path& gameRoot) {
	std::error_code failure;
	std::filesystem::directory_iterator entries(PackRoot(gameRoot), failure);
	const std::filesystem::directory_iterator end;
	std::optional<GameBuild> latest;
	for (; !failure && entries != end; entries.increment(failure)) {
		const auto name = entries->path().filename().u8string();
		const auto revision = GameBuild::Parse(std::string(name.begin(), name.end()));
		if (!revision || revision->Value() == 0) {
			continue;
		}
		if (!entries->is_directory(failure)) {
			continue;
		}
		const auto carrier = entries->path() / "NDF_Win.dat";
		if (!std::filesystem::exists(carrier, failure)) {
			continue;
		}
		if (std::filesystem::is_regular_file(carrier, failure) && (!latest || *revision > *latest)) {
			latest = revision;
		}
	}
	return failure ? std::nullopt : latest;
}

std::filesystem::path BaselinePackLayout::CounterpartFor(
	const std::filesystem::path& gameRoot,
	const std::string_view payloadPath
) {
	return PackRoot(gameRoot) / std::filesystem::path(payloadPath);
}
}
