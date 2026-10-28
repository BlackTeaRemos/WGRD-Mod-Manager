#pragma once

#include "domain/types/network/DhtNodeObservation.h"
#include "domain/types/network/NetworkDiagnosticEvent.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <map>
#include <string>
#include <vector>

namespace wgrd::domain {
struct SwarmStatus {
	std::map<std::string, std::int64_t> metrics;
	std::map<std::string, std::string> transportProperties;
	std::string transportVersion;
	std::string bootstrapNodes;
	bool running = false;
	bool dhtRunning = false;
	bool dhtStatisticsAvailable = false;
	std::chrono::steady_clock::time_point statisticsObservedAt;
	std::vector<DhtNodeObservation> dhtObservations;
	std::vector<NetworkDiagnosticEvent> networkEvents;
	std::optional<NetworkDiagnosticEvent> lastListenFailure;
	std::optional<NetworkDiagnosticEvent> ipv4BindEvent;
	std::optional<NetworkDiagnosticEvent> ipv6BindEvent;
	std::uint64_t omittedNetworkEvents = 0;
	std::uint64_t dhtNodes = 0;
	std::uint32_t listenPort = 0;
	std::string listenInterface;
	std::uint64_t downloadRate = 0;
	std::uint64_t uploadRate = 0;
	std::uint64_t trackerReplies = 0;
	std::uint64_t trackerPeers = 0;
	std::uint64_t trackerFailures = 0;
	std::string lastTrackerError;
};
}
