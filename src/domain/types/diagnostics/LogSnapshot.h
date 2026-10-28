#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace wgrd::domain {
struct LogSnapshot {
	std::filesystem::path path;
	std::string runToken;
	std::string failure;
	std::uint64_t bytesWritten = 0;
	std::uint64_t segmentsWritten = 0;
	std::uint64_t maximumBytes = 0;
	bool capacityReached = false;
	std::vector<std::string> recentLines;
};
}
