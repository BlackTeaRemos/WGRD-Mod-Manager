#include "gui/shell/close/ExitDialog.h"
#include "gui/modals/Surface.h"

#include <imgui.h>

namespace wgrd::gui {
void ExitDialog::Open(const bool suggestTray, const bool activeWork) {
	_requested = true;
	_suggestTray = suggestTray;
	_activeWork = activeWork;
	_shown = false;
}

bool ExitDialog::TraySuggestionShown() const {
	return _suggestTray && _shown;
}

WindowCloseChoice ExitDialog::Draw(ApplicationState& state) {
	if (_requested) {
		ImGui::OpenPopup("Close manager");
		_requested = false;
	}
	WindowCloseChoice choice = WindowCloseChoice::None;
	if (ModalSurface::Begin("Close manager", nullptr, 380.0f)) {
		_shown = true;
		if (_activeWork) {
			ImGui::TextUnformatted("Work is still active");
			ImGui::TextUnformatted("Transfers continue while hidden");
		}
		if (_suggestTray) {
			ImGui::TextUnformatted("Keep seeding in tray");
			ImGui::TextUnformatted("Help others download faster");
		}
		bool tray = state.BackgroundOnClose();
		if (ImGui::Checkbox("Close to tray", &tray)) {
			state.SetBackgroundOnClose(tray);
		}
		if (ImGui::Button("Keep open") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			choice = WindowCloseChoice::KeepOpen;
		}
		ImGui::SetItemDefaultFocus();
		ImGui::SameLine();
		if (ImGui::Button("Hide to tray")) {
			choice = WindowCloseChoice::Background;
		}
		ImGui::SameLine();
		if (ImGui::Button("Exit")) {
			choice = WindowCloseChoice::Exit;
		}
		if (choice != WindowCloseChoice::None) {
			ImGui::CloseCurrentPopup();
		}
		ModalSurface::End();
	}
	return choice;
}
}
