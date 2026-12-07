#include "manager/order/OrderFileGateway.h"
#include "manager/profile/Store.h"
#include "manager/profile/game/Scanner.h"
#include "manager/profile/game/Vault.h"
#include "manager/service/order/Service.h"
#include "manager/service/profile/Service.h"
#include "manager/text/ServiceText.h"

#include <catch2/catch_test_macros.hpp>

#include <Windows.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using wgrd::domain::InstallFolder;
using wgrd::domain::SteamAccount;
using wgrd::manager::GameProfileScanner;
using wgrd::manager::GameProfileVault;
using wgrd::manager::ProfileService;

namespace {
constexpr std::string_view ACCOUNT = "73266764";

class TemporaryTree {
public:
	explicit TemporaryTree(const std::string_view label) {
		_root = std::filesystem::temp_directory_path() / "wgrd-profile-switch" / label;

		std::error_code failure;
		std::filesystem::remove_all(_root, failure);
		std::filesystem::create_directories(_root, failure);
	}

	~TemporaryTree() {
		std::error_code failure;
		std::filesystem::remove_all(_root, failure);
	}

	[[nodiscard]] const std::filesystem::path& Root() const {
		return _root;
	}

private:
	std::filesystem::path _root;
};

InstallFolder Folder(const std::string_view name) {
	const auto folder = InstallFolder::Parse(name);
	REQUIRE(folder.has_value());
	return *folder;
}

wgrd::domain::GameInstallation MakeInstallation(const std::filesystem::path& root) {
	const std::filesystem::path mods = root / "Mods";

	std::error_code failure;
	std::filesystem::create_directories(mods / "alpha_mod", failure);
	std::filesystem::create_directories(mods / "gamma_mod", failure);

	return wgrd::domain::GameInstallation{root, mods, mods / "load_order.txt"};
}

std::filesystem::path LivePath(const std::filesystem::path& remote) {
	return remote / (std::string(GameProfileScanner::LIVE_NAME) + std::string(GameProfileScanner::FILE_EXTENSION));
}

void WriteGameProfile(const std::filesystem::path& target, const std::string_view decks) {
	std::error_code failure;
	std::filesystem::create_directories(target.parent_path(), failure);

	std::ofstream output(target, std::ios::binary | std::ios::trunc);
	output << GameProfileVault::MAGIC << decks;
}

std::string ReadWhole(const std::filesystem::path& source) {
	std::ifstream input(source, std::ios::binary);

	return std::string(
		std::istreambuf_iterator<char>(input),
		std::istreambuf_iterator<char>()
	);
}
}

TEST_CASE("switching away keeps the live game profile with its own profile") {
	const TemporaryTree tree("keep-on-switch");

	const std::filesystem::path remote = tree.Root() / "userdata" / std::string(ACCOUNT);
	const std::filesystem::path live = LivePath(remote);

	const std::string defaultBytes("default\0decks\x7Ftail", 18);
	WriteGameProfile(live, defaultBytes);

	std::vector<SteamAccount> accounts;
	accounts.push_back(SteamAccount{std::string(ACCOUNT), remote, true});

	wgrd::manager::OrderService order(MakeInstallation(tree.Root()));
	ProfileService profiles(tree.Root() / "profiles", order, accounts);

	REQUIRE(profiles.Active() == ProfileService::DEFAULT_NAME);

	order.SetEnabled(Folder("alpha_mod"), true);
	REQUIRE(profiles.CaptureCurrent("aicclassic").has_value());
	REQUIRE(profiles.Activate("aicclassic").has_value());

	const std::string modBytes("mod\0decks\x01tail", 14);
	WriteGameProfile(live, modBytes);

	REQUIRE(profiles.Activate(ProfileService::DEFAULT_NAME).has_value());

	REQUIRE(ReadWhole(live) == std::string(GameProfileVault::MAGIC) + defaultBytes);

	REQUIRE(profiles.Activate("aicclassic").has_value());

	REQUIRE(ReadWhole(live) == std::string(GameProfileVault::MAGIC) + modBytes);
}

TEST_CASE("switching without a live game profile still succeeds") {
	const TemporaryTree tree("keep-without-live");

	const std::filesystem::path remote = tree.Root() / "userdata" / std::string(ACCOUNT);

	std::vector<SteamAccount> accounts;
	accounts.push_back(SteamAccount{std::string(ACCOUNT), remote, true});

	wgrd::manager::OrderService order(MakeInstallation(tree.Root()));
	ProfileService profiles(tree.Root() / "profiles", order, accounts);

	REQUIRE(profiles.CaptureCurrent("ladder").has_value());
	REQUIRE(profiles.Activate("ladder").has_value());
	REQUIRE(profiles.Activate(ProfileService::DEFAULT_NAME).has_value());
}

TEST_CASE("Startup restores disabled positions") {
    const TemporaryTree tree("disabled-startup");
    const auto installation = MakeInstallation(tree.Root());
    const wgrd::manager::ProfileStore store(tree.Root() / "profiles" / "shared");
    const wgrd::domain::LoadOrder saved({
        {Folder("gamma_mod"), false},
        {Folder("alpha_mod"), true},
        {Folder("absent_mod"), false}
    });
    REQUIRE(store.Save(wgrd::domain::Profile("ladder", saved)));
    REQUIRE(store.WriteActive("ladder"));

    bool externalOrder = false;
    SECTION("Saved positions retained") {
    }
    SECTION("External order retained") {
        externalOrder = true;
    }
    const wgrd::domain::LoadOrder live = externalOrder
        ? wgrd::domain::LoadOrder({{Folder("alpha_mod"), true}, {Folder("gamma_mod"), true}})
        : wgrd::domain::LoadOrder({{Folder("alpha_mod"), true}});
    REQUIRE(wgrd::manager::OrderFileGateway::Write(installation.orderFile, live).has_value());
    const std::string before = ReadWhole(installation.orderFile);

    wgrd::manager::OrderService order(installation);
    const ProfileService profiles(tree.Root() / "profiles", order, {});
    const auto restored = profiles.Load("ladder");
    REQUIRE(restored.has_value());
    REQUIRE(order.Current().entries.size() == 3);
    REQUIRE(restored->Order().Entries().size() == 3);
    REQUIRE(order.Current().entries[0].folder == Folder(externalOrder ? "alpha_mod" : "gamma_mod"));
    REQUIRE(order.Current().entries[0].enabled == externalOrder);
    REQUIRE(order.Current().entries[1].folder == Folder(externalOrder ? "gamma_mod" : "alpha_mod"));
    REQUIRE(order.Current().entries[1].enabled);
    REQUIRE(order.Current().entries[2].folder == Folder("absent_mod"));
    REQUIRE_FALSE(order.Current().entries[2].enabled);
    for (std::size_t index = 0; index < order.Current().entries.size(); ++index) {
        REQUIRE(restored->Order().Entries()[index].folder == order.Current().entries[index].folder);
        REQUIRE(restored->Order().Entries()[index].enabled == order.Current().entries[index].enabled);
    }
    REQUIRE(ReadWhole(installation.orderFile) == before);
}

TEST_CASE("Active removal applies default") {
    const TemporaryTree tree("remove-active-default");
    const auto installation = MakeInstallation(tree.Root());
    const std::filesystem::path remote = tree.Root() / "userdata" / std::string(ACCOUNT);
    const std::filesystem::path live = LivePath(remote);
    WriteGameProfile(live, "default");

    wgrd::manager::OrderService order(installation);
    ProfileService profiles(tree.Root() / "profiles", order,
        {SteamAccount{std::string(ACCOUNT), remote, true}});
    order.SetEnabled(Folder("alpha_mod"), true);
    REQUIRE(profiles.CaptureCurrent("ladder").has_value());
    WriteGameProfile(live, "ladderprogress");
    order.SetChangeHandler([&profiles]() {
        profiles.SyncActive();
    });

    REQUIRE(profiles.Remove(profiles.Active()).has_value());
    REQUIRE(profiles.Active() == ProfileService::DEFAULT_NAME);
    REQUIRE_FALSE(profiles.Load("ladder").has_value());
    REQUIRE(order.Current().enabledCount == 0);
    REQUIRE(ReadWhole(live) == "ESAVdefault");

    order.SetEnabled(Folder("gamma_mod"), true);
    const auto fallback = profiles.Load(ProfileService::DEFAULT_NAME);
    REQUIRE(fallback.has_value());
    REQUIRE(fallback->Order().EnabledFolders().size() == 1);
    REQUIRE(fallback->Order().EnabledFolders().front() == Folder("gamma_mod"));
}

TEST_CASE("Failed activation restores state") {
    const TemporaryTree tree("activation-rollback");
    const auto installation = MakeInstallation(tree.Root());
    const std::filesystem::path remote = tree.Root() / "userdata" / std::string(ACCOUNT);
    const std::filesystem::path live = LivePath(remote);
    const std::filesystem::path profileFolder = tree.Root() / "profiles" / std::string(ACCOUNT);
    WriteGameProfile(live, "default");

    wgrd::manager::OrderService order(installation);
    ProfileService profiles(tree.Root() / "profiles", order,
        {SteamAccount{std::string(ACCOUNT), remote, true}});
    order.SetEnabled(Folder("alpha_mod"), true);
    REQUIRE(profiles.CaptureCurrent("ladder").has_value());
    WriteGameProfile(live, "progress");
    const std::string previousOrder = ReadWhole(installation.orderFile);
    const auto previousEntries = order.Current().entries;
    const wgrd::manager::ProfileStore store(profileFolder);

    bool hadLive = true;
    auto expectedError = wgrd::domain::ProfileError::Unwritable;
    std::error_code failure;
    SECTION("Order write fails") {
        std::filesystem::create_directory(installation.orderFile.string() + ".tmp", failure);
        expectedError = wgrd::domain::ProfileError::ApplyFailed;
    }
    SECTION("Marker write fails") {
        std::filesystem::create_directory(profileFolder / "active.tmp", failure);
    }
    SECTION("Game replacement fails") {
        std::filesystem::create_directory(live.string() + ".tmp", failure);
        expectedError = wgrd::domain::ProfileError::GameProfileRejected;
    }
    SECTION("Missing live restored") {
        REQUIRE(std::filesystem::remove(live, failure));
        hadLive = false;
        std::filesystem::create_directory(profileFolder / "active.tmp", failure);
    }
    REQUIRE_FALSE(failure);

    const auto activated = profiles.Activate(ProfileService::DEFAULT_NAME);
    REQUIRE_FALSE(activated.has_value());
    REQUIRE(activated.error() == expectedError);
    REQUIRE(profiles.Active() == "ladder");
    REQUIRE(store.ReadActive() == "ladder");
    REQUIRE(ReadWhole(installation.orderFile) == previousOrder);
    REQUIRE(order.Current().entries.size() == previousEntries.size());
    for (std::size_t index = 0; index < previousEntries.size(); ++index) {
        REQUIRE(order.Current().entries[index].folder == previousEntries[index].folder);
        REQUIRE(order.Current().entries[index].enabled == previousEntries[index].enabled);
    }
    if (hadLive) {
        REQUIRE(ReadWhole(live) == "ESAVprogress");
    } else {
        REQUIRE_FALSE(std::filesystem::exists(live));
    }
}

TEST_CASE("Active removal preserves failures") {
    const TemporaryTree tree("remove-active-failed");
    wgrd::manager::OrderService order(MakeInstallation(tree.Root()));
    ProfileService profiles(tree.Root() / "profiles", order, {});
    order.SetEnabled(Folder("alpha_mod"), true);
    REQUIRE(profiles.CaptureCurrent("ladder").has_value());

    std::error_code failure;
    std::filesystem::create_directory(tree.Root() / "profiles" / "shared" / "active.tmp", failure);
    REQUIRE_FALSE(failure);

    const auto removed = profiles.Remove("ladder");
    REQUIRE_FALSE(removed.has_value());
    REQUIRE(removed.error() == wgrd::domain::ProfileError::Unwritable);
    REQUIRE(profiles.Load("ladder").has_value());
    REQUIRE(profiles.Active() == "ladder");
    REQUIRE(order.Current().enabledCount == 1);
}

TEST_CASE("Profile writes preserve originals") {
    const TemporaryTree tree("profile-write-failed");
    const std::filesystem::path folder = tree.Root() / "profiles";
    const wgrd::manager::ProfileStore store(folder);
    const wgrd::domain::Profile original("ladder",
        wgrd::domain::LoadOrder({{Folder("alpha_mod"), true}}));
    REQUIRE(store.Save(original));
    REQUIRE(store.WriteActive("ladder"));

    std::error_code failure;
    std::filesystem::create_directory(folder / "ladder.wgrdp.tmp", failure);
    REQUIRE_FALSE(failure);
    std::filesystem::create_directory(folder / "active.tmp", failure);
    REQUIRE_FALSE(failure);

    REQUIRE_FALSE(store.Save(wgrd::domain::Profile("ladder", wgrd::domain::LoadOrder())));
    REQUIRE_FALSE(store.WriteActive(ProfileService::DEFAULT_NAME));
    const auto preserved = store.Load("ladder");
    REQUIRE(preserved.has_value());
    REQUIRE(preserved->Order().EnabledCount() == 1);
    REQUIRE(store.ReadActive() == "ladder");
}

TEST_CASE("Removal failures preserve saves") {
    const TemporaryTree tree("remove-preserves-save");
    const std::filesystem::path folder = tree.Root() / "profiles";
    const wgrd::manager::ProfileStore store(folder);
    REQUIRE(store.Save(wgrd::domain::Profile("ladder", wgrd::domain::LoadOrder())));
    const std::filesystem::path game = store.GameProfilePathFor("ladder");
    WriteGameProfile(game, "retained");

    std::filesystem::path locked;
    SECTION("Metadata deletion fails") {
        locked = folder / "ladder.wgrdp";
    }
    SECTION("Game deletion fails") {
        locked = game;
    }

    const HANDLE handle = CreateFileW(locked.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(handle != INVALID_HANDLE_VALUE);
    const bool removed = store.Remove("ladder");
    const BOOL closed = CloseHandle(handle);
    REQUIRE(closed);
    REQUIRE_FALSE(removed);
    REQUIRE(store.Load("ladder").has_value());
    REQUIRE(ReadWhole(game) == "ESAVretained");
    REQUIRE_FALSE(std::filesystem::exists(game.string() + ".remove"));
}

TEST_CASE("Capture reports marker failure") {
    const TemporaryTree tree("capture-marker-failed");
    wgrd::manager::OrderService order(MakeInstallation(tree.Root()));
    ProfileService profiles(tree.Root() / "profiles", order, {});
    order.SetEnabled(Folder("alpha_mod"), true);

    const std::filesystem::path folder = tree.Root() / "profiles" / "shared";
    std::error_code failure;
    std::filesystem::create_directory(folder / "active.tmp", failure);
    REQUIRE_FALSE(failure);

    const auto captured = profiles.CaptureCurrent("ladder");
    REQUIRE_FALSE(captured.has_value());
    REQUIRE(captured.error() == wgrd::domain::ProfileError::Unwritable);
    REQUIRE(profiles.LastMessage() == wgrd::manager::text::PROFILE_ACTIVE_FAILED);
    REQUIRE(profiles.Active() == ProfileService::DEFAULT_NAME);
    REQUIRE(profiles.Profiles().size() == 2);
    const auto retained = profiles.Load("ladder");
    REQUIRE(retained.has_value());
    REQUIRE(retained->Order().EnabledCount() == 1);
    const wgrd::manager::ProfileStore store(folder);
    REQUIRE(store.ReadActive() == ProfileService::DEFAULT_NAME);
}
