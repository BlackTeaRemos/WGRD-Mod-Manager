#include "downloader/transfer/diagnostics/SwarmDiagnostics.h"

#include <catch2/catch_test_macros.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/aux_/stack_allocator.hpp>
#include <libtorrent/performance_counters.hpp>
#include <libtorrent/session_stats.hpp>

#include <chrono>

TEST_CASE("network observations retain evidence") {
	libtorrent::aux::stack_allocator allocator;
	libtorrent::counters counters;
	const int metric = libtorrent::find_metric_idx("dht.dht_nodes");
	REQUIRE(metric >= 0);
	counters.set_value(metric, 150);
	const int incomingMetric = libtorrent::find_metric_idx("dht.dht_messages_in");
	REQUIRE(incomingMetric >= 0);
	counters.set_value(incomingMetric, 77);
	libtorrent::session_stats_alert total(allocator, counters);
	libtorrent::dht_stats_alert empty(allocator, {}, {}, {},
		libtorrent::udp::endpoint(libtorrent::make_address("2001:db8::1"), 6881));
	wgrd::domain::SwarmStatus status;
	const auto now = std::chrono::steady_clock::now();

	wgrd::downloader::SwarmDiagnostics::Observe(status, {&total, &empty}, now);
	REQUIRE(status.dhtStatisticsAvailable);
	REQUIRE(status.metrics.at("dht.dht_messages_in") == 77);
	REQUIRE(status.dhtNodes == 150);
	REQUIRE(status.dhtObservations.size() == 1);
	REQUIRE(status.dhtObservations.front().nodes == 0);

	wgrd::downloader::SwarmDiagnostics::Observe(status, {&empty}, now + std::chrono::seconds(1));
	REQUIRE(status.dhtNodes == 150);
	REQUIRE(status.dhtObservations.size() == 1);

	libtorrent::listen_succeeded_alert listening(allocator,
		libtorrent::make_address("2001:db8::1"), 6881, libtorrent::socket_type_t::utp);
	const libtorrent::error_code failure = boost::asio::error::access_denied;
	libtorrent::listen_failed_alert failed(allocator, "adapter",
		libtorrent::make_address("192.0.2.1"), 6881,
		libtorrent::operation_t::sock_bind, failure, libtorrent::socket_type_t::utp);
	wgrd::downloader::SwarmDiagnostics::Observe(status, {&listening, &failed}, now);
	REQUIRE(status.ipv4BindEvent.has_value());
	REQUIRE(status.ipv4BindEvent->failure);
	REQUIRE(status.ipv4BindEvent->message.find("192.0.2.1") == std::string::npos);
	REQUIRE(status.ipv4BindEvent->message.find("code=") != std::string::npos);
	REQUIRE(status.ipv6BindEvent.has_value());
	REQUIRE_FALSE(status.ipv6BindEvent->failure);

	for (int eventNumber = 0; eventNumber < 40; ++eventNumber) {
		wgrd::downloader::SwarmDiagnostics::Observe(status, {&failed}, now);
	}
	REQUIRE(status.networkEvents.size() == 32);
	REQUIRE(status.omittedNetworkEvents == 10);

	wgrd::downloader::SwarmDiagnostics::Observe(status, {}, now + std::chrono::seconds(7));
	REQUIRE_FALSE(status.dhtStatisticsAvailable);
	REQUIRE(status.dhtNodes == 0);
	REQUIRE(status.dhtObservations.empty());
	REQUIRE(status.metrics.empty());
	REQUIRE(status.ipv4BindEvent.has_value());
	REQUIRE(status.ipv4BindEvent->observedAt == now);
}
