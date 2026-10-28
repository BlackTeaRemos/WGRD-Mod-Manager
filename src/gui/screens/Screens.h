#pragma once

#include "gui/screens/catalog/Screen.h"
#include "gui/screens/order/Screen.h"
#include "gui/screens/profiles/Screen.h"
#include "gui/screens/publish/Screen.h"
#include "gui/screens/ScreenArea.h"
#include "gui/screens/transfers/Screen.h"
#include "gui/state/ApplicationServices.h"
#include "gui/state/ApplicationState.h"
#include "gui/settings/GameLocationControls.h"

namespace wgrd::gui {
class Screens {
public:
	void Draw(const ScreenArea& area, ApplicationState& state, const ApplicationServices& services);

private:
	GameLocationControls _location;
	CatalogScreen _catalog;
	OrderScreen _order;
	TransfersScreen _transfers;
	ProfilesScreen _profiles;
	PublishScreen _publish;
};
}
