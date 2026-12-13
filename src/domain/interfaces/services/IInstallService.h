#pragma once

#include "domain/types/status/InstallProgress.h"

#include <cstdint>
#include <expected>
#include <string_view>

namespace wgrd::domain {
enum class InstallStartError {
	Busy
	, UnknownIdentifier
	, ManifestMissing
	, ManifestRejected
	, NothingToDo
	, NameConflict
	, FolderOwnershipUnknown
};

class IInstallService {
public:
	virtual ~IInstallService() = 0;
	[[nodiscard]] virtual std::expected<void, InstallStartError> FetchDetails(std::string_view identifier) = 0;

	[[nodiscard]] virtual std::expected<void, InstallStartError> Start(
		std::string_view identifier
	) = 0;

	[[nodiscard]] virtual std::expected<void, InstallStartError> Verify(
		std::string_view identifier
	) = 0;

	[[nodiscard]] virtual InstallProgress Progress() const = 0;

	[[nodiscard]] virtual std::uint64_t CompletedInstalls() const = 0;
	[[nodiscard]] virtual std::uint64_t CompletedOlderRevisionFirstInstalls() const = 0;
	[[nodiscard]] virtual std::uint64_t RequestedDownloads() const = 0;

	[[nodiscard]] virtual std::uint64_t SettledAttempts() const = 0;

	virtual void Poll() = 0;

	virtual void Cancel() = 0;
};

inline IInstallService::~IInstallService() = default;
}
