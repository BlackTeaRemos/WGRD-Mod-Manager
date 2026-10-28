#pragma once

#include <chrono>
#include <cstdint>
#include <string>

namespace wgrd::domain {
struct DhtNodeObservation {
	std::string endpoint;
	std::string nodeId;
	std::uint64_t nodes = 0;
	std::chrono::steady_clock::time_point observedAt;
};
}
