#pragma once

#include "domain/interfaces/preferences/IWindowPreferences.h"

namespace wgrd::gui {
class DeckPreparationTip {
public:
	void Open();
	void Draw(const domain::IWindowPreferences* preferences);

private:
	bool _requested = false;
	bool _loaded = false;
	bool _seen = false;
};
}
