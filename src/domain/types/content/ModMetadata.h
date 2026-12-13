#pragma once

#include "domain/types/game/GameBuild.h"

#include <cstddef>
#include <optional>
#include <string>

namespace wgrd::domain {
enum class ModDelivery {
	Current, Layered, Unsupported
};

struct ModMetadata {
	bool present = false;
	std::string name;
	std::string version;
	std::string author;
	std::string description;
	std::string builtFromRevision;
	std::string createdWith;
	std::size_t packCount = 0;
	ModDelivery delivery = ModDelivery::Current;
	std::string tier;
    bool appendsTier = false;
	std::optional<GameBuild> sourceRevision;

	bool operator==(const ModMetadata& other) const = default;
};
}
