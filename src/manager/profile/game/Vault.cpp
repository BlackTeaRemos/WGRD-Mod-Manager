#include "manager/profile/game/Vault.h"

#include <array>
#include <fstream>
#include <system_error>

namespace wgrd::manager {
bool GameProfileVault::CarriesMagic(const std::filesystem::path& path) {
	std::ifstream input(path, std::ios::binary);
	if (!input) {
		return false;
	}

	std::array<char, 4> header{};
	input.read(header.data(), static_cast<std::streamsize>(header.size()));

	if (input.gcount() != static_cast<std::streamsize>(header.size())) {
		return false;
	}

	return std::string_view(header.data(), header.size()) == MAGIC;
}

std::expected<void, GameProfileVaultError> GameProfileVault::Verify_(
	const std::filesystem::path& source
) {
	std::error_code failure;

	if (!std::filesystem::is_regular_file(source, failure) || failure) {
		return std::unexpected(GameProfileVaultError::SourceMissing);
	}

	const std::uintmax_t size = std::filesystem::file_size(source, failure);
	if (failure || size > MAXIMUM_BYTES) {
		return std::unexpected(GameProfileVaultError::SourceOversized);
	}

	if (!CarriesMagic(source)) {
		return std::unexpected(GameProfileVaultError::SourceForeign);
	}

	return {};
}

std::expected<void, GameProfileVaultError> GameProfileVault::Copy_(
    const std::filesystem::path& source,
    const std::filesystem::path& destination
) {
    std::filesystem::path temporary = destination;
    temporary += ".tmp";
    std::error_code failure;
    std::filesystem::copy_file(source, temporary, std::filesystem::copy_options::overwrite_existing, failure);
    if (failure) {
        std::error_code cleanup;
        if (std::filesystem::is_regular_file(temporary, cleanup)) {
            std::filesystem::remove(temporary, cleanup);
        }
        return std::unexpected(GameProfileVaultError::CopyFailed);
    }
    std::filesystem::rename(temporary, destination, failure);
    if (failure) {
        std::error_code cleanup;
        std::filesystem::remove(temporary, cleanup);
        return std::unexpected(GameProfileVaultError::CopyFailed);
    }
    return {};
}

std::expected<void, GameProfileVaultError> GameProfileVault::Capture(
    const std::filesystem::path& live,
    const std::filesystem::path& stored
) {
    const auto verified = Verify_(live);
    if (!verified.has_value()) {
        return verified;
    }

    std::error_code failure;
    if (!stored.parent_path().empty()) {
        std::filesystem::create_directories(stored.parent_path(), failure);
    }
    if (failure) {
        return std::unexpected(GameProfileVaultError::CopyFailed);
    }
    return Copy_(live, stored);
}

std::expected<void, GameProfileVaultError> GameProfileVault::Restore(
    const std::filesystem::path& stored,
    const std::filesystem::path& live
) {
    const auto verified = Verify_(stored);
    if (!verified.has_value()) {
        return verified;
    }

    std::error_code failure;
    const bool present = std::filesystem::exists(live, failure);
    if (failure) {
        return std::unexpected(GameProfileVaultError::BackupFailed);
    }
    if (present) {
        if (!std::filesystem::is_regular_file(live, failure) || failure) {
            return std::unexpected(GameProfileVaultError::BackupFailed);
        }
        std::filesystem::path backup = live;
        backup += BACKUP_SUFFIX;
        if (!Copy_(live, backup).has_value()) {
            return std::unexpected(GameProfileVaultError::BackupFailed);
        }
    }
    return Copy_(stored, live);
}

std::expected<void, GameProfileVaultError> GameProfileVault::Rollback(
    const std::filesystem::path& live,
    const bool hadLive
) {
    if (hadLive) {
        std::filesystem::path backup = live;
        backup += BACKUP_SUFFIX;
        return Copy_(backup, live);
    }

    std::error_code failure;
    std::filesystem::remove(live, failure);
    if (failure) {
        return std::unexpected(GameProfileVaultError::CopyFailed);
    }
    return {};
}
}
