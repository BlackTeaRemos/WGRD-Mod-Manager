#pragma once

#include "domain/types/network/SwarmStatus.h"
#include "domain/interfaces/diagnostics/IRunLog.h"

#include <chrono>
#include <vector>

namespace libtorrent {
struct alert;
}

namespace wgrd::downloader {
class SwarmDiagnostics {
public:
	static void Observe(domain::SwarmStatus& status,
		const std::vector<libtorrent::alert*>& alerts,
		std::chrono::steady_clock::time_point now, domain::IRunLog* log = nullptr);

private:
	static constexpr std::size_t MAXIMUM_EVENTS = 32;
	static constexpr std::size_t MAXIMUM_MESSAGE_LENGTH = 2048;
	static constexpr std::size_t MAXIMUM_DHT_OBSERVATIONS = 64;
	static constexpr std::chrono::seconds OBSERVATION_LIFETIME{5};

	static void Record_(domain::SwarmStatus& status, const libtorrent::alert& alert,
		bool failure, std::chrono::steady_clock::time_point now, domain::IRunLog* log);
};
}
