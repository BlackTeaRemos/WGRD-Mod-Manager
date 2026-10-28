#pragma once

#include "domain/interfaces/services/ISwarmService.h"
#include "gui/screens/ScreenArea.h"

namespace wgrd::gui {
class SwarmNetworkPanel {
public:
	[[nodiscard]] float Draw(const ScreenArea& area, float top,
		const domain::ISwarmService* swarm);

private:
	bool _detailsExpanded = false;
};
}
