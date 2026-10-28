#include "manager/diagnostics/RunLog.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <format>
#include <string>

TEST_CASE("run logs remain bounded") {
	const auto folder = std::filesystem::temp_directory_path()
		/ std::format("wgrd-log-{}-{}", GetCurrentProcessId(), GetTickCount64());
	{
		wgrd::manager::RunLog first(folder);
		const auto initial = first.Snapshot();
		REQUIRE(initial.failure.empty());
		REQUIRE_FALSE(initial.path.empty());
		wgrd::manager::RunLog second(folder);
		REQUIRE(second.Snapshot().failure.empty());
		REQUIRE(second.Snapshot().path != initial.path);

		const std::string message = "first\nsecond\tquoted\"";
		first.Write("escaping", message);
		const auto escaped = first.Snapshot();
		const auto record = nlohmann::json::parse(escaped.recentLines.back());
		REQUIRE(record.at("message").get<std::string>() == "Details withheld");
		REQUIRE_FALSE(record.contains("utc"));
		REQUIRE_FALSE(record.contains("pid"));
		REQUIRE(record.contains("run"));
		REQUIRE(record.contains("elapsed_ms"));
		REQUIRE(record.contains("sequence"));

		std::string numericMessage;
		for (int field = 0; field < 500; ++field) {
			numericMessage += "peers=1 ";
		}
		for (int entry = 0; entry < 700; ++entry) {
			first.Write("torrent_snapshot", numericMessage);
		}
		const auto rotated = first.Snapshot();
		REQUIRE(rotated.failure.empty());
		REQUIRE(rotated.segmentsWritten >= 2);
		REQUIRE(rotated.bytesWritten <= rotated.maximumBytes);
		REQUIRE(rotated.recentLines.size() == 64);
		REQUIRE_FALSE(rotated.capacityReached);
		REQUIRE(rotated.path != second.Snapshot().path);
	}
	std::filesystem::remove_all(folder);
}
