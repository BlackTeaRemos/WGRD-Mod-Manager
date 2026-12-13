#include "gui/Application.h"

namespace wgrd::gui {
void Application::HandleClose_() {
	if (_state.BackgroundRequested()) {
		_state.ClearBackgroundRequest();
		if (!_window.CloseRequested() && !_state.ExitRequested()) {
			SaveWindow_();
			if (_services.diagnostics != nullptr) {
				_services.diagnostics->Write("background_requested", "Tray requested");
			}
			_window.Background(true);
			return;
		}
	}
	if (!_window.CloseRequested() && !_state.ExitRequested()) {
		return;
	}
	const bool explicitExit = _window.ExplicitExitRequested() || _state.ExitRequested();
	_window.AcknowledgeClose();
	_state.ClearExitRequest();

	if (_state.BackgroundOnClose() && !explicitExit) {
		SaveWindow_();
		if (_services.diagnostics != nullptr) {
			_services.diagnostics->Write("background_requested", "Tray requested");
		}
		_window.Background(true);
		return;
	}
	const bool installing = _services.install != nullptr && _services.install->Progress().Busy();
	const bool publishing = _services.publish != nullptr && _services.publish->Progress().Busy();
	const bool updating = _services.updates != nullptr && _services.updates->Status().Busy();
	const bool activeWork = installing || publishing || updating;
	const bool suggestTray = !_traySuggestionSeen && !explicitExit;
	if (activeWork || suggestTray) {
		_state.CloseSettings();
		_state.CloseDetail();
		_closeDialog.Open(suggestTray, activeWork);
		if (!_window.Visible()) {
			_window.Restore();
		}
		return;
	}
	if (_services.diagnostics != nullptr) {
		_services.diagnostics->Write("exit_requested", "No active work");
	}
	_exitConfirmed = true;
}

void Application::DrawCloseDialog_() {
	const WindowCloseChoice choice = _closeDialog.Draw(_state);
	if (_closeDialog.TraySuggestionShown() && !_traySuggestionSeen) {
		_traySuggestionSeen = true;
		SaveWindow_();
	}
	if ((choice == WindowCloseChoice::KeepOpen || choice == WindowCloseChoice::Background) && _services.gameLocation != nullptr) {
		_services.gameLocation->CancelSelection();
	}
	if (choice == WindowCloseChoice::Background) {
		SaveWindow_();
		if (_services.diagnostics != nullptr) {
			_services.diagnostics->Write("background_requested", "Tray requested");
		}
		_window.Background(true);
	} else if (choice == WindowCloseChoice::Exit) {
		if (_services.diagnostics != nullptr) {
			_services.diagnostics->Write("exit_confirmed", "User confirmed exit");
		}
		_exitConfirmed = true;
	}
}

void Application::SaveWindow_() const {
	if (_services.windowPreferences != nullptr) {
		auto preferences = _window.CapturePlacement(_state.BackgroundOnClose());
		preferences.traySuggestionSeen = _traySuggestionSeen;
		const auto stored = _services.windowPreferences->Load();
		preferences.deckPreparationSeen = stored.deckPreparationSeen;
		preferences.setupTutorialSeen = stored.setupTutorialSeen || _setupTutorialCompletionHandled;
		const bool saved = _services.windowPreferences->Save(preferences);
		(void)saved;
	}
}

}
