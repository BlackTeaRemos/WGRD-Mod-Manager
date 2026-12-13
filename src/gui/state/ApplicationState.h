#pragma once

#include "gui/state/SetupTutorial.h"

#include <string>

namespace wgrd::gui {
enum class Screen {
	Catalog
	, Order
	, Transfers
	, Profiles
	, Publish
};

enum class TutorialRequest {
	None
	, FirstUse
	, Restart
};

class ApplicationState {
public:
	[[nodiscard]] SetupTutorial& Setup() noexcept;
	[[nodiscard]] Screen ActiveScreen() const noexcept;
	void SetScreen(Screen screen) noexcept;

	[[nodiscard]] bool SettingsOpen() const noexcept;
	void OpenSettings() noexcept;
	void CloseSettings() noexcept;

	void RequestTutorial(TutorialRequest request) noexcept;
	[[nodiscard]] TutorialRequest ConsumeTutorialRequest() noexcept;

	[[nodiscard]] bool DetailOpen() const noexcept;
	[[nodiscard]] const std::string& DetailTarget() const noexcept;
	void OpenDetail(std::string target);
	void CloseDetail() noexcept;

	[[nodiscard]] std::size_t SelectedProfile() const noexcept;
	void SelectProfile(std::size_t index) noexcept;

	[[nodiscard]] std::size_t PublishStep() const noexcept;
	void SetPublishStep(std::size_t step) noexcept;

	[[nodiscard]] std::size_t CatalogFilter() const noexcept;
	void SetCatalogFilter(std::size_t filter) noexcept;

	[[nodiscard]] const std::string& PublishFolder() const noexcept;
	void SelectPublishFolder(std::string folder);

	[[nodiscard]] bool ExitRequested() const noexcept;
	void RequestExit() noexcept;
	void ClearExitRequest() noexcept;
	[[nodiscard]] bool BackgroundRequested() const noexcept;
	void RequestBackground() noexcept;
	void ClearBackgroundRequest() noexcept;
	[[nodiscard]] bool BackgroundOnClose() const noexcept;
	void SetBackgroundOnClose(bool enabled) noexcept;

private:
	SetupTutorial _setup;
	Screen _screen = Screen::Catalog;
	bool _settingsOpen = false;
	TutorialRequest _tutorialRequest = TutorialRequest::None;
	std::string _detailTarget;
	std::size_t _selectedProfile = 0;
	std::size_t _publishStep = 0;
	std::size_t _catalogFilter = 0;
	std::string _publishFolder;
	bool _exitRequested = false;
	bool _backgroundRequested = false;
	bool _backgroundOnClose = false;
};
}
