#include "gui/screens/order/tip/DeckPreparation.h"

#include "gui/modals/Surface.h"

#include <imgui.h>

namespace wgrd::gui {
void DeckPreparationTip::Draw(const domain::IWindowPreferences* preferences, const TutorialRequest request) {
	if (!_loaded && preferences != nullptr && request != TutorialRequest::None) {
		_seen = preferences->Load().deckPreparationSeen;
		_loaded = true;
	}
	constexpr const char* TITLE = "Before playing with mods";
	if (request == TutorialRequest::Restart || (request == TutorialRequest::FirstUse && !_seen)) {
		ImGui::OpenPopup(TITLE);
	}
	bool open = true;
	if (ModalSurface::Begin(TITLE, &open, 400.0f)) {
		if (!_seen) {
			_seen = true;
			if (preferences != nullptr) {
				auto stored = preferences->Load();
				stored.deckPreparationSeen = true;
				const bool saved = preferences->Save(stored);
				(void)saved;
			}
		}
		ImGui::TextUnformatted("Launch without mods first");
		ImGui::Spacing();
		ImGui::TextUnformatted("Remove decks using");
		ImGui::BulletText("South Africa");
		ImGui::BulletText("Italy");
		ImGui::BulletText("ANZAC");
		ImGui::Spacing();
		ImGui::TextUnformatted("Then enable your mods");
		if (ImGui::Button("Got it") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::SetItemDefaultFocus();
		ModalSurface::End();
	}
}
}
