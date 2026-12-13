#include "manager/tests/PausedInstallPlan.h"
#include "manager/tests/publishing/PublicationOwnershipFixture.h"

#include "manager/manifest/Codec.h"
#include "manager/service/install/Service.h"
#include "manager/trust/ManifestAuthenticator.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <thread>

TEST_CASE("Cancellation stops planned fetch") {
    wgrd::manager::tests::PublicationOwnershipFixture fixture;
    const auto published = fixture.publisher.Publish("demo");
    REQUIRE(published.has_value());

    const auto sealed = fixture.publisher.Store().Load(published->manifestDigest);
    REQUIRE(sealed.has_value());
    const wgrd::manager::ManifestAuthenticator authenticator(fixture.registry);
    const auto authenticated = authenticator.Authenticate(*sealed);
    REQUIRE(authenticated.has_value());
    const wgrd::manager::ManifestCodec codec(fixture.policy);
    const auto manifest = codec.Decode(authenticated->payload);
    REQUIRE(manifest.has_value());

    fixture.tree.WriteFile("ConsumerMods/demo/pack.dat", 1, 0);
    wgrd::manager::tests::PausedInstallPlan plan;
    wgrd::manager::tests::CopyingFetcher fetcher(*manifest, fixture.modsDirectory / "demo");
    wgrd::manager::InstallService service(
        fixture.tree.Root() / "ConsumerMods",
        fixture.dataDirectory,
        fixture.receiver,
        fixture.publisher.Store(),
        authenticator,
        codec,
        plan,
        fixture.hasher,
        fetcher,
        fixture.defaultStore,
        nullptr,
        &plan
    );

    REQUIRE(service.Start(published->identifier).has_value());
    const bool comparing = plan.AwaitComparison(std::chrono::seconds(5));
    if (!comparing) {
        plan.Release();
        service.Cancel();
    }
    REQUIRE(comparing);

    std::jthread cancelling([&service]() {
        service.Cancel();
    });
    const bool abandoned = plan.AwaitCancellation(std::chrono::seconds(5));
    plan.Release();
    cancelling.join();

    REQUIRE(abandoned);
    REQUIRE(fetcher.Served() == 0);
    REQUIRE(service.Progress().phase == wgrd::domain::InstallPhase::Idle);
    REQUIRE(service.CompletedInstalls() == 0);
    REQUIRE(service.CompletedOlderRevisionFirstInstalls() == 0);
    REQUIRE(service.SettledAttempts() == 1);
}
