#include "manager/service/profile/Service.h"

#include "manager/profile/game/Vault.h"
#include "manager/text/ServiceText.h"

#include <system_error>

namespace wgrd::manager {
std::expected<void, domain::ProfileError> ProfileService::KeepLiveGameProfile_(
    const std::string_view incoming
) {
    if (_active.empty() || _active == incoming) {
        return {};
    }

    const auto outgoing = _store->Load(_active);
    if (!outgoing.has_value() || outgoing->Account().empty()) {
        return {};
    }

    const std::filesystem::path live = LivePathFor_(outgoing->Account());
    if (live.empty()) {
        return {};
    }

    std::error_code probe;
    if (!std::filesystem::is_regular_file(live, probe) || probe) {
        return {};
    }

    const auto captured = GameProfileVault::Capture(
        live,
        _store->GameProfilePathFor(_active)
    );

    if (!captured.has_value()) {
        _message = text::PROFILE_GAME_REJECTED;
        return std::unexpected(domain::ProfileError::GameProfileRejected);
    }

    return {};
}

std::expected<void, domain::ProfileError> ProfileService::Activate(const std::string_view name) {
    const auto profile = _store->Load(name);
    if (!profile.has_value()) {
        _message = text::PROFILE_NOT_FOUND;
        return std::unexpected(domain::ProfileError::NotFound);
    }
    if (!_order->Current().located) {
        _message = text::NO_INSTALLATION;
        return std::unexpected(domain::ProfileError::NoInstallation);
    }

    std::filesystem::path live;
    bool hadLive = false;
    if (_store->HoldsGameProfile(profile->Name()) && !profile->Account().empty()) {
        live = LivePathFor_(profile->Account());
        if (live.empty()) {
            _message = text::PROFILE_GAME_MISSING;
            return std::unexpected(domain::ProfileError::GameProfileMissing);
        }

        std::error_code failure;
        hadLive = std::filesystem::exists(live, failure);
        const bool usable = !hadLive || std::filesystem::is_regular_file(live, failure);
        if (failure || !usable) {
            _message = text::PROFILE_GAME_REJECTED;
            return std::unexpected(domain::ProfileError::GameProfileRejected);
        }
    }

    const auto kept = KeepLiveGameProfile_(profile->Name());
    if (!kept.has_value()) {
        return kept;
    }

    const domain::LoadOrder previousOrder = ComposeLive_();
    if (!_order->Apply(profile->Order())) {
        _message = text::PROFILE_ORDER_FAILED;
        return std::unexpected(domain::ProfileError::ApplyFailed);
    }

    const auto fail = [&](const domain::ProfileError error, const std::string_view message,
                          const bool restoreGame) -> std::expected<void, domain::ProfileError> {
        const bool gameRestored = !restoreGame || GameProfileVault::Rollback(live, hadLive).has_value();
        const bool orderRestored = _order->Apply(previousOrder);
        if (!gameRestored || !orderRestored) {
            _message = "Profile rollback failed";
            return std::unexpected(domain::ProfileError::RollbackFailed);
        }
        _message = message;
        return std::unexpected(error);
    };

    if (!live.empty()) {
        const auto restored = GameProfileVault::Restore(_store->GameProfilePathFor(profile->Name()), live);
        if (!restored.has_value()) {
            return fail(domain::ProfileError::GameProfileRejected, text::PROFILE_GAME_REJECTED, false);
        }
    }
    if (!_store->WriteActive(profile->Name())) {
        return fail(domain::ProfileError::Unwritable, text::PROFILE_ACTIVE_FAILED, !live.empty());
    }

    Refresh();
    _message = std::string(text::ACTIVATED_PREFIX) + profile->Name();
    return {};
}

std::expected<void, domain::ProfileError> ProfileService::Remove(const std::string_view name) {
    const std::string removedName(name);
    if (removedName == DEFAULT_NAME) {
        _message = text::PROFILE_DEFAULT_KEPT;
        return std::unexpected(domain::ProfileError::DefaultProtected);
    }
    if (!_store->Holds(removedName)) {
        _message = text::PROFILE_NOT_FOUND;
        return std::unexpected(domain::ProfileError::NotFound);
    }

    if (_active == removedName) {
        const auto activated = Activate(DEFAULT_NAME);
        if (!activated.has_value()) {
            return activated;
        }
    }
    if (!_store->Remove(removedName)) {
        Refresh();
        _message = text::PROFILE_DELETE_FAILED;
        return std::unexpected(domain::ProfileError::Unwritable);
    }

    Refresh();
    _message = std::string(text::DELETED_PREFIX) + removedName;
    return {};
}
}
