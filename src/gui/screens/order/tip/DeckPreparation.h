#pragma once

#include "domain/interfaces/preferences/IWindowPreferences.h"
#include "gui/state/ApplicationState.h"

namespace wgrd::gui {
class DeckPreparationTip {
public:
	void Draw(const domain::IWindowPreferences* preferences, TutorialRequest request);

private:
	bool _loaded = false;
	bool _seen = false;
};
}
