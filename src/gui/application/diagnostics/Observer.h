#pragma once

#include "gui/state/ApplicationServices.h"
#include "gui/platform/Win32Window.h"

#include <chrono>
#include <string>

namespace wgrd::gui {
class RuntimeDiagnostics {
public:
	void Observe(const ApplicationServices& services, const Win32Window& window);

private:
	std::string _lastState;
	std::chrono::steady_clock::time_point _lastSnapshot;
};
}
