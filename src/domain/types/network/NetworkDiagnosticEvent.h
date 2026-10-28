#pragma once

#include <chrono>
#include <string>

namespace wgrd::domain {
struct NetworkDiagnosticEvent {
	std::chrono::steady_clock::time_point observedAt;
	std::string message;
	bool failure = false;
};
}
