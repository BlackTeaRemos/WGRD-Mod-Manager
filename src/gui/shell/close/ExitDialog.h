#pragma once

#include "gui/shell/close/WindowCloseChoice.h"
#include "gui/state/ApplicationState.h"

namespace wgrd::gui {
class ExitDialog {
public:
	void Open(bool suggestTray, bool activeWork);
	[[nodiscard]] bool TraySuggestionShown() const;
	[[nodiscard]] WindowCloseChoice Draw(ApplicationState& state);

private:
	bool _requested = false;
	bool _suggestTray = false;
	bool _activeWork = false;
	bool _shown = false;
};
}
