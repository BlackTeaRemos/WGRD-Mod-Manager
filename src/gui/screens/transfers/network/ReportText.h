#pragma once

#include "domain/types/network/SwarmStatus.h"

#include <chrono>
#include <string>

namespace wgrd::gui {
class NetworkReportText {
public:
	[[nodiscard]] static std::string Build(const domain::SwarmStatus& status,
		std::chrono::steady_clock::time_point now);

	[[nodiscard]] static std::string Describe(const domain::NetworkDiagnosticEvent& event,
		std::chrono::steady_clock::time_point now);
};
}
