#pragma once

#include "domain/interfaces/content/IManifestBuilder.h"
#include "domain/interfaces/services/IBaselineIndexService.h"
#include "manager/install/EmptyChunkCatalogue.h"

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace wgrd::manager::tests {
class PausedInstallPlan final : public domain::IManifestBuilder, public domain::IBaselineIndexService {
public:
    PausedInstallPlan() = default;

    ~PausedInstallPlan() override = default;

    [[nodiscard]] std::expected<domain::ModManifest, domain::ManifestBuildError> Build(
        const std::filesystem::path&,
        const domain::PublisherFingerprint&,
        std::string_view,
        std::uint64_t
    ) const override {
        std::unique_lock lock(_guard);
        _entered = true;
        _condition.notify_all();
        _condition.wait(lock, [this]() {
            return _released;
        });
        return domain::ModManifest();
    }

    void Start() override {
    }

    void Stop() override {
    }

    [[nodiscard]] bool AwaitCounterparts(
        std::span<const std::string>,
        const std::function<bool()>& abandon
    ) override {
        const std::scoped_lock lock(_guard);
        _abandon = abandon;
        return true;
    }

    [[nodiscard]] domain::BaselineIndexStatus Status() const override {
        return {};
    }

    [[nodiscard]] const domain::IHeldChunkCatalogue& Catalogue() const override {
        return _catalogue;
    }

    [[nodiscard]] bool AwaitComparison(const std::chrono::milliseconds timeout) const {
        std::unique_lock lock(_guard);
        return _condition.wait_for(lock, timeout, [this]() {
            return _entered;
        });
    }

    [[nodiscard]] bool AwaitCancellation(const std::chrono::milliseconds timeout) const {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            {
                const std::scoped_lock lock(_guard);
                if (_abandon && _abandon()) {
                    return true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }

    void Release() {
        const std::scoped_lock lock(_guard);
        _released = true;
        _condition.notify_all();
    }

private:
    EmptyChunkCatalogue _catalogue;
    mutable std::mutex _guard;
    mutable std::condition_variable _condition;
    mutable bool _entered = false;
    bool _released = false;
    std::function<bool()> _abandon;
};
}
