#include "manager/inspect/OrderInspector.h"

#include <catch2/catch_test_macros.hpp>

using wgrd::domain::Annotation;
using wgrd::domain::AnnotationCategory;
using wgrd::domain::AnnotationSeverity;
using wgrd::domain::GameBuild;
using wgrd::domain::InstalledMod;
using wgrd::domain::InstallFolder;
using wgrd::domain::LoadOrder;
using wgrd::domain::OrderEntry;
using wgrd::manager::OrderInspector;

namespace {
InstallFolder MakeFolder(const std::string_view name) {
	const auto folder = InstallFolder::Parse(name);
	REQUIRE(folder.has_value());
	return *folder;
}

InstalledMod MakeMod(const std::string_view name, std::vector<std::uint32_t> builds,
    wgrd::domain::ModDelivery delivery = wgrd::domain::ModDelivery::Current,
    const bool appendsTier = false) {
	std::vector<GameBuild> parsed;
	for (const std::uint32_t build : builds) {
		parsed.emplace_back(build);
	}
	wgrd::domain::ModMetadata metadata;
	metadata.delivery = delivery;
    metadata.appendsTier = appendsTier;
	return InstalledMod{MakeFolder(name), std::move(parsed), std::move(metadata)};
}
}

TEST_CASE("matching mod is silent") {
	const LoadOrder order(std::vector{OrderEntry{MakeFolder("alpha"), true}});
	const std::vector<InstalledMod> installed{MakeMod("alpha", {131635})};

	const OrderInspector inspector;
	REQUIRE(inspector.Inspect(order, installed).empty());
}

TEST_CASE("absent folder blocks") {
	const LoadOrder order(std::vector{OrderEntry{MakeFolder("ghost"), true}});
	const std::vector<InstalledMod> installed;

	const OrderInspector inspector;
	const std::vector<Annotation> annotations = inspector.Inspect(order, installed);

	REQUIRE(annotations.size() == 1);
	REQUIRE(annotations.front().category == AnnotationCategory::FolderAbsent);
	REQUIRE(annotations.front().severity == AnnotationSeverity::Blocking);
	REQUIRE(annotations.front().folder.Value() == "ghost");
}

TEST_CASE("disabled entries are skipped") {
	const LoadOrder order(std::vector{OrderEntry{MakeFolder("ghost"), false}});
	const std::vector<InstalledMod> installed;

	const OrderInspector inspector;
	REQUIRE(inspector.Inspect(order, installed).empty());
}

TEST_CASE("reports every absent entry") {
	const LoadOrder order(std::vector{
			OrderEntry{MakeFolder("good"), true}, OrderEntry{MakeFolder("ghost"), true}, OrderEntry{MakeFolder("vanished"), true}
		}
	);
	const std::vector<InstalledMod> installed{MakeMod("good", {131635}, wgrd::domain::ModDelivery::Layered)};

	const OrderInspector inspector;
	REQUIRE(inspector.Inspect(order, installed).size() == 2);
}

TEST_CASE("emits no other category") {
	const LoadOrder order(std::vector{
			OrderEntry{MakeFolder("good"), true}, OrderEntry{MakeFolder("ghost"), true}, OrderEntry{MakeFolder("hidden"), false}
		}
	);
	const std::vector<InstalledMod> installed{MakeMod("good", {131635}, wgrd::domain::ModDelivery::Layered)};

	const OrderInspector inspector;
	for (const Annotation& annotation : inspector.Inspect(order, installed)) {
		REQUIRE(annotation.category == AnnotationCategory::FolderAbsent);
	}
}

TEST_CASE("Native baseline permits layers") {
    const LoadOrder order(std::vector{
        OrderEntry{MakeFolder("baseline"), true},
        OrderEntry{MakeFolder("layer"), true},
        OrderEntry{MakeFolder("disabled"), false}
    });
    const std::vector<InstalledMod> installed{
        MakeMod("baseline", {131635}),
        MakeMod("layer", {}, wgrd::domain::ModDelivery::Layered),
        MakeMod("disabled", {131635})
    };

    const OrderInspector inspector;
    REQUIRE(inspector.Inspect(order, installed).empty());
}

TEST_CASE("Multiple native baselines rejected") {
    const LoadOrder order(std::vector{
        OrderEntry{MakeFolder("first"), true},
        OrderEntry{MakeFolder("second"), true},
        OrderEntry{MakeFolder("layer"), true}
    });
    const std::vector<InstalledMod> installed{
        MakeMod("first", {131635}),
        MakeMod("second", {131635}),
        MakeMod("layer", {}, wgrd::domain::ModDelivery::Layered)
    };

    const OrderInspector inspector;
    const auto annotations = inspector.Inspect(order, installed);
    REQUIRE(annotations.size() == 2);
    for (const auto& annotation : annotations) {
        REQUIRE(annotation.category == AnnotationCategory::DeliveryIsolation);
    }
}

TEST_CASE("Replace preserves layered capacity") {
    std::vector<OrderEntry> entries{OrderEntry{MakeFolder("baseline"), true}};
    std::vector<InstalledMod> installed{MakeMod("baseline", {131635})};
    for (std::size_t index = 0; index < 32; ++index) {
        const std::string name = "layer" + std::to_string(index);
        entries.push_back(OrderEntry{MakeFolder(name), true});
        installed.push_back(MakeMod(name, {}, wgrd::domain::ModDelivery::Layered));
    }
    const OrderInspector inspector;
    REQUIRE(inspector.Inspect(LoadOrder(entries), installed).empty());

    entries.push_back(OrderEntry{MakeFolder("overflow"), true});
    installed.push_back(MakeMod("overflow", {}, wgrd::domain::ModDelivery::Layered));
    const auto annotations = inspector.Inspect(LoadOrder(entries), installed);
    REQUIRE(annotations.size() == 33);
    for (const auto& annotation : annotations) {
        REQUIRE(annotation.category == AnnotationCategory::LayerLimit);
    }
}

TEST_CASE("Append tier consumes capacity") {
    std::vector<OrderEntry> entries{OrderEntry{MakeFolder("baseline"), true}};
    std::vector<InstalledMod> installed{
        MakeMod("baseline", {131635}, wgrd::domain::ModDelivery::Current, true)
    };
    for (std::size_t index = 0; index < 31; ++index) {
        const std::string name = "layer" + std::to_string(index);
        entries.push_back(OrderEntry{MakeFolder(name), true});
        installed.push_back(MakeMod(name, {}, wgrd::domain::ModDelivery::Layered));
    }
    const OrderInspector inspector;
    REQUIRE(inspector.Inspect(LoadOrder(entries), installed).empty());

    entries.push_back(OrderEntry{MakeFolder("overflow"), true});
    installed.push_back(MakeMod("overflow", {}, wgrd::domain::ModDelivery::Layered));
    const auto annotations = inspector.Inspect(LoadOrder(entries), installed);
    REQUIRE(annotations.size() == 32);
    for (const auto& annotation : annotations) {
        REQUIRE(annotation.category == AnnotationCategory::LayerLimit);
    }
}
