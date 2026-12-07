#include "manager/tests/InstallServiceTestSupport.h"

#include "manager/hash/Blake3Hasher.h"
#include "manager/install/InstalledReleaseStore.h"
#include "manager/manifest/Builder.h"
#include "manager/manifest/Codec.h"
#include "manager/manifest/Store.h"
#include "manager/payload/PayloadPathPolicy.h"
#include "manager/service/install/Service.h"
#include "manager/service/publish/Service.h"
#include "manager/trust/DirectoryKeyRegistry.h"
#include "manager/trust/ManifestAuthenticator.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

using wgrd::domain::InstallPhase;
using wgrd::manager::Blake3Hasher;
using wgrd::manager::DirectoryKeyRegistry;
using wgrd::manager::InstallService;
using wgrd::manager::InstalledReleaseStore;
using wgrd::manager::ManifestAuthenticator;
using wgrd::manager::ManifestBuilder;
using wgrd::manager::ManifestCodec;
using wgrd::manager::ManifestStore;
using wgrd::manager::ManifestStoreError;
using wgrd::manager::PayloadPathPolicy;
using wgrd::manager::PublishService;
using wgrd::manager::tests::AwaitPhase;
using wgrd::manager::tests::CopyingFetcher;
using wgrd::manager::tests::FixedSizeChunker;
using wgrd::manager::tests::ReadAll;
using wgrd::manager::tests::StubTorrentBuilder;
using wgrd::manager::tests::TemporaryTree;
using wgrd::manager::tests::WritePayload;

TEST_CASE("Verification preserves installed release") {
    const TemporaryTree publisher("verification-publisher");
    const TemporaryTree consumer("verification-consumer");
    const std::filesystem::path publisherMods = publisher.Root() / "Mods";
    const std::filesystem::path consumerMods = consumer.Root() / "Mods";
    const std::filesystem::path installedFolder = consumerMods / "example";
    const std::filesystem::path installedPayload = installedFolder / "pack.dat";
    const std::filesystem::path installedEmpty = installedFolder / "empty.dat";

    WritePayload(publisherMods / "example" / "pack.dat", 9000, 5);
    WritePayload(publisherMods / "example" / "empty.dat", 0, 0);

    const FixedSizeChunker chunker;
    const Blake3Hasher hasher;
    const PayloadPathPolicy pathPolicy;
    const StubTorrentBuilder torrentBuilder;
    const ManifestCodec codec(pathPolicy);
    const ManifestBuilder manifestBuilder(chunker, hasher, pathPolicy);
    DirectoryKeyRegistry registry(publisher.Root() / "registry");
    wgrd::manager::AnnounceReceiver receiver(registry, nullptr);

    PublishService publishService(
        publisherMods, publisher.Root(), chunker, hasher, pathPolicy,
        torrentBuilder, receiver, receiver, registry
    );
    REQUIRE(publishService.CreateKey(
        "tester", publisher.Root() / "publisher.wgrdkey", "correct horse battery"
    ).has_value());
    registry.Reload();

    const auto published = publishService.Publish("example");
    REQUIRE(published.has_value());
    const auto announce = receiver.Retained(published->identifier);
    REQUIRE(announce.has_value());
    const auto sealed = publishService.Store().Load(announce->manifestDigest.ToHex());
    REQUIRE(sealed.has_value());
    const ManifestAuthenticator authenticator(registry);
    const auto authenticated = authenticator.Authenticate(*sealed);
    REQUIRE(authenticated.has_value());
    const auto manifest = codec.Decode(authenticated->payload);
    REQUIRE(manifest.has_value());
    CopyingFetcher fetcher(*manifest, publisherMods / "example");
    const InstalledReleaseStore installedStore(consumer.Root() / "installed");

    InstallService service(
        consumerMods, consumer.Root(), receiver, publishService.Store(),
        authenticator, codec, manifestBuilder, hasher, fetcher,
        installedStore, nullptr, nullptr
    );
    REQUIRE(service.Start(published->identifier).has_value());
    REQUIRE(AwaitPhase(service, InstallPhase::Done, std::chrono::seconds(20)));
    const auto installed = installedStore.Find(published->identifier);
    REQUIRE(installed.has_value());
    const auto served = fetcher.Served();

    const auto publishNewer = [&]() {
        WritePayload(publisherMods / "example" / "pack.dat", 9000, 9);
        const auto newer = publishService.Publish("example");
        REQUIRE(newer.has_value());
        REQUIRE(newer->version > installed->version);
    };

    SECTION("Intact retained revision") {
        publishNewer();
        const auto original = ReadAll(installedPayload);

        REQUIRE(service.Verify(published->identifier).has_value());
        REQUIRE(AwaitPhase(service, InstallPhase::Done, std::chrono::seconds(20)));

        REQUIRE(service.Progress().version == installed->version);
        REQUIRE(ReadAll(installedPayload) == original);
    }

    SECTION("Damaged retained revision") {
        publishNewer();
        WritePayload(installedPayload, 9000, 17);
        const auto damaged = ReadAll(installedPayload);

        REQUIRE(service.Verify(published->identifier).has_value());
        REQUIRE(AwaitPhase(service, InstallPhase::Failed, std::chrono::seconds(20)));

        REQUIRE(service.Progress().message == "Installed release repair unavailable");
        REQUIRE(service.Progress().version == installed->version);
        REQUIRE(ReadAll(installedPayload) == damaged);
    }

    SECTION("Missing empty file") {
        REQUIRE(std::filesystem::remove(installedEmpty));

        REQUIRE(service.Verify(published->identifier).has_value());
        REQUIRE(AwaitPhase(service, InstallPhase::Done, std::chrono::seconds(20)));

        REQUIRE(std::filesystem::is_regular_file(installedEmpty));
        REQUIRE(std::filesystem::file_size(installedEmpty) == 0);
    }

    SECTION("Wrong sized empty file") {
        WritePayload(installedEmpty, 4, 3);

        REQUIRE(service.Verify(published->identifier).has_value());
        REQUIRE(AwaitPhase(service, InstallPhase::Done, std::chrono::seconds(20)));

        REQUIRE(std::filesystem::file_size(installedEmpty) == 0);
    }

    REQUIRE(fetcher.Served() == served);
    REQUIRE(installedStore.Find(published->identifier) == installed);
}

TEST_CASE("Manifest cache binds digest") {
    const TemporaryTree tree("manifest-cache-integrity");
    const ManifestStore store(tree.Root() / "manifests");
    const Blake3Hasher hasher;
    const std::vector<std::uint8_t> sealed{1, 2, 3};
    const std::string digest = hasher.Hash(std::as_bytes(std::span(sealed))).ToHex();
    const auto saved = store.Save(digest, sealed);
    REQUIRE(saved.has_value());
    REQUIRE(store.Load(digest).value() == sealed);
    REQUIRE(store.Holds(digest));

    const std::vector<std::uint8_t> changed{1, 2, 4};
    const auto rejected = store.Save(digest, changed);
    REQUIRE_FALSE(rejected.has_value());
    REQUIRE(rejected.error() == ManifestStoreError::DigestRejected);
    REQUIRE(store.Load(digest).value() == sealed);

    {
        std::ofstream output(*saved, std::ios::binary | std::ios::trunc);
        REQUIRE(output.good());
        output.write(reinterpret_cast<const char*>(changed.data()), static_cast<std::streamsize>(changed.size()));
    }

    const auto loaded = store.Load(digest);
    REQUIRE_FALSE(loaded.has_value());
    REQUIRE(loaded.error() == ManifestStoreError::DigestRejected);
    REQUIRE_FALSE(store.Holds(digest));
}
