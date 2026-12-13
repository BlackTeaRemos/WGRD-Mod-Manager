#pragma once

#include "domain/types/status/PatcherStatus.h"

#include <imgui.h>

namespace wgrd::gui {
enum class SetupStep {
	Inactive
	, CheckPatcher
	, InstallPatcher
	, OpenProfiles
	, EnterName
	, SaveProfile
	, ReturnCatalog
	, Finished
};

class SetupTutorial {
public:
	void Start() noexcept;
	void Dismiss() noexcept;
	[[nodiscard]] SetupStep Step() const noexcept;
	[[nodiscard]] bool Active() const noexcept;
	[[nodiscard]] bool Finished() const noexcept;

	void BeginFrame() noexcept;
	void ObservePatcher(const domain::PatcherStatus& status) noexcept;
	void ObserveScreen(bool profiles, bool catalog) noexcept;
	void ObserveName(bool present) noexcept;
	void ProfileSaved() noexcept;

	void Mark(SetupStep step, ImVec2 topLeft, ImVec2 bottomRight);
	void Draw();

private:
	[[nodiscard]] const char* Instruction_() const noexcept;

	SetupStep _step = SetupStep::Inactive;
	SetupStep _targetStep = SetupStep::Inactive;
	ImVec2 _targetTop{};
	ImVec2 _targetBottom{};
	bool _patcherBusy = false;
};
}
