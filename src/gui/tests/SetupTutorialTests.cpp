#include "gui/state/ApplicationState.h"

#include <catch2/catch_test_macros.hpp>

using wgrd::domain::PatcherStatus;
using wgrd::domain::UpdatePhase;
using wgrd::gui::ApplicationState;
using wgrd::gui::Screen;
using wgrd::gui::SetupStep;
using wgrd::gui::SetupTutorial;

TEST_CASE("Setup follows successful actions") {
	ApplicationState state;
	auto& setup = state.Setup();
	REQUIRE_FALSE(setup.Active());
	setup.Start();
	REQUIRE(setup.Step() == SetupStep::CheckPatcher);

	PatcherStatus status;
	status.phase = UpdatePhase::Checking;
	setup.ObservePatcher(status);
	REQUIRE(setup.Step() == SetupStep::CheckPatcher);

	status.phase = UpdatePhase::Available;
	setup.ObservePatcher(status);
	REQUIRE(setup.Step() == SetupStep::InstallPatcher);

	status.phase = UpdatePhase::Downloading;
	setup.ObservePatcher(status);
	REQUIRE(setup.Step() == SetupStep::InstallPatcher);

	status.phase = UpdatePhase::Failed;
	setup.ObservePatcher(status);
	REQUIRE(setup.Step() == SetupStep::CheckPatcher);

	status.present = true;
	status.layeredReady = false;
	status.phase = UpdatePhase::Available;
	setup.ObservePatcher(status);
	REQUIRE(setup.Step() == SetupStep::InstallPatcher);

	status.phase = UpdatePhase::UpToDate;
	status.layeredReady = true;
	setup.ObservePatcher(status);
	REQUIRE(setup.Step() == SetupStep::OpenProfiles);

	state.SetScreen(Screen::Profiles);
	REQUIRE(setup.Step() == SetupStep::EnterName);
	setup.ObserveName(true);
	REQUIRE(setup.Step() == SetupStep::SaveProfile);
	setup.ObserveName(false);
	REQUIRE(setup.Step() == SetupStep::EnterName);
	setup.ObserveName(true);

	state.SetScreen(Screen::Catalog);
	REQUIRE(setup.Step() == SetupStep::OpenProfiles);
	REQUIRE_FALSE(setup.Finished());

	state.SetScreen(Screen::Profiles);
	setup.ObserveName(true);
	setup.ProfileSaved();
	REQUIRE(setup.Step() == SetupStep::ReturnCatalog);
	state.SetScreen(Screen::Order);
	REQUIRE_FALSE(setup.Finished());
	state.SetScreen(Screen::Catalog);
	REQUIRE(setup.Finished());
	REQUIRE_FALSE(setup.Active());
}

TEST_CASE("Ready patcher skips installation") {
	SetupTutorial setup;
	setup.Start();
	PatcherStatus status;
	status.present = true;
	status.layeredReady = true;
	setup.ObservePatcher(status);
	REQUIRE(setup.Step() == SetupStep::OpenProfiles);
	setup.ObserveScreen(true, false);
	REQUIRE(setup.Step() == SetupStep::EnterName);
}

TEST_CASE("Setup can restart") {
	SetupTutorial setup;
	setup.Dismiss();
	REQUIRE_FALSE(setup.Finished());
	setup.Start();
	setup.Dismiss();
	REQUIRE(setup.Finished());
	setup.Start();
	REQUIRE(setup.Active());
	REQUIRE(setup.Step() == SetupStep::CheckPatcher);
}
