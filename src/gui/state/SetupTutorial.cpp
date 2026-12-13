#include "gui/state/SetupTutorial.h"

#include "gui/design/FontLibrary.h"
#include "gui/design/Tokens.h"

#include <algorithm>

namespace wgrd::gui {
void SetupTutorial::Start() noexcept {
	_step = SetupStep::CheckPatcher;
	_patcherBusy = false;
	BeginFrame();
}

void SetupTutorial::Dismiss() noexcept {
	if (Active()) {
		_step = SetupStep::Finished;
	}
}

SetupStep SetupTutorial::Step() const noexcept {
	return _step;
}

bool SetupTutorial::Active() const noexcept {
	return _step != SetupStep::Inactive && _step != SetupStep::Finished;
}

bool SetupTutorial::Finished() const noexcept {
	return _step == SetupStep::Finished;
}

void SetupTutorial::BeginFrame() noexcept {
	_targetStep = SetupStep::Inactive;
}

void SetupTutorial::ObservePatcher(const domain::PatcherStatus& status) noexcept {
	if (_step != SetupStep::CheckPatcher && _step != SetupStep::InstallPatcher) {
		return;
	}
	_patcherBusy = status.Busy();
	if (status.present && status.layeredReady && !_patcherBusy
		&& status.phase != domain::UpdatePhase::Failed && status.phase != domain::UpdatePhase::Available) {
		_step = SetupStep::OpenProfiles;
	} else if (status.phase == domain::UpdatePhase::Available || status.phase == domain::UpdatePhase::Downloading) {
		_step = SetupStep::InstallPatcher;
	} else {
		_step = SetupStep::CheckPatcher;
	}
}

void SetupTutorial::ObserveScreen(const bool profiles, const bool catalog) noexcept {
	if (_step == SetupStep::OpenProfiles && profiles) {
		_step = SetupStep::EnterName;
	} else if ((_step == SetupStep::EnterName || _step == SetupStep::SaveProfile) && !profiles) {
		_step = SetupStep::OpenProfiles;
	} else if (_step == SetupStep::ReturnCatalog && catalog) {
		_step = SetupStep::Finished;
	}
}

void SetupTutorial::ObserveName(const bool present) noexcept {
	if (_step == SetupStep::EnterName || _step == SetupStep::SaveProfile) {
		_step = present ? SetupStep::SaveProfile : SetupStep::EnterName;
	}
}

void SetupTutorial::ProfileSaved() noexcept {
	if (_step == SetupStep::EnterName || _step == SetupStep::SaveProfile) {
		_step = SetupStep::ReturnCatalog;
	}
}

void SetupTutorial::Mark(const SetupStep step, ImVec2 topLeft, ImVec2 bottomRight) {
	if (!Active() || _step != step) {
		return;
	}
	const ImDrawList* const canvas = ImGui::GetWindowDrawList();
	const ImVec2 clipMin = canvas->GetClipRectMin();
	const ImVec2 clipMax = canvas->GetClipRectMax();
	topLeft = ImVec2(std::max(topLeft.x, clipMin.x), std::max(topLeft.y, clipMin.y));
	bottomRight = ImVec2(std::min(bottomRight.x, clipMax.x), std::min(bottomRight.y, clipMax.y));
	if (bottomRight.x <= topLeft.x || bottomRight.y <= topLeft.y) {
		return;
	}
	_targetStep = step;
	_targetTop = topLeft;
	_targetBottom = bottomRight;
}

const char* SetupTutorial::Instruction_() const noexcept {
	switch (_step) {
		case SetupStep::CheckPatcher:
			return _patcherBusy ? "Checking for patcher" : "Click Check patcher";
		case SetupStep::InstallPatcher:
			return _patcherBusy ? "Installing patcher" : "Install available patcher";
		case SetupStep::OpenProfiles:
			return "Open Profiles";
		case SetupStep::EnterName:
			return "Enter a profile name";
		case SetupStep::SaveProfile:
			return "Save your new profile";
		case SetupStep::ReturnCatalog:
			return "Return to Catalog";
		default:
			return "";
	}
}

void SetupTutorial::Draw() {
	if (!Active() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
		return;
	}
	const ImGuiViewport* const viewport = ImGui::GetMainViewport();
	const ImVec2 low(viewport->WorkPos.x + 8.0f, viewport->WorkPos.y + 8.0f);
	const ImVec2 high(viewport->WorkPos.x + viewport->WorkSize.x - 8.0f,
		viewport->WorkPos.y + viewport->WorkSize.y - 8.0f);
	const float width = std::min(260.0f, std::max(1.0f, high.x - low.x));
	constexpr float HEIGHT = 100.0f;
	constexpr float GAP = 10.0f;
	ImVec2 position(high.x - width, low.y + 32.0f);
	const bool targeted = _targetStep == _step;
	if (targeted) {
		ImDrawList* const canvas = ImGui::GetForegroundDrawList();
		canvas->AddRect(ImVec2(_targetTop.x - 2.0f, _targetTop.y - 2.0f),
			ImVec2(_targetBottom.x + 2.0f, _targetBottom.y + 2.0f), tokens::ADVISORY, 0.0f, 0, 2.0f);
		if (_targetBottom.x + GAP + width <= high.x) {
			position = ImVec2(_targetBottom.x + GAP, _targetTop.y);
		} else if (_targetTop.x - GAP - width >= low.x) {
			position = ImVec2(_targetTop.x - GAP - width, _targetTop.y);
		} else {
			position = ImVec2(_targetTop.x, _targetTop.y - GAP - HEIGHT >= low.y
				? _targetTop.y - GAP - HEIGHT : _targetBottom.y + GAP);
		}
	}
	position.x = std::clamp(position.x, low.x, std::max(low.x, high.x - width));
	position.y = std::clamp(position.y, low.y, std::max(low.y, high.y - HEIGHT));
	ImGui::SetNextWindowPos(position, ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(width, 0.0f), ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, tokens::SURFACE_RAISED);
	ImGui::PushStyleColor(ImGuiCol_Border, tokens::ADVISORY);
	constexpr ImGuiWindowFlags FLAGS = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove
		| ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing
		| ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_AlwaysAutoResize;
	if (ImGui::Begin("Setup tutorial", nullptr, FLAGS)) {
		ImGui::PushFont(design::FontLibrary::For(FontRole::Heading), 13.0f);
		ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(tokens::ADVISORY),
			"Setup %d of 6", static_cast<int>(_step));
		ImGui::PopFont();
		ImGui::PushFont(design::FontLibrary::For(FontRole::Body), 13.0f);
		ImGui::TextUnformatted(Instruction_());
		if (!targeted && (_step == SetupStep::EnterName || _step == SetupStep::SaveProfile)) {
			ImGui::TextUnformatted("Scroll to profile editor");
		}
		ImGui::PopFont();
		ImGui::PushFont(design::FontLibrary::For(FontRole::Label), 10.0f);
		if (ImGui::Button("Skip setup")) {
			Dismiss();
		}
		ImGui::PopFont();
	}
	ImGui::End();
	ImGui::PopStyleColor(2);
	ImGui::PopStyleVar(3);
}
}
