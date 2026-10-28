#pragma once

#include "gui/state/ApplicationServices.h"

#include <string>

namespace wgrd::gui {
class RuntimeDiagnosticsPanel {
public:
	static void Draw(const ApplicationServices& services, std::string& notice);
};
}
