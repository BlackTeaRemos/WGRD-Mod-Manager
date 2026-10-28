#include "downloader/transfer/diagnostics/SwarmDiagnostics.h"

#include "downloader/transfer/diagnostics/Metrics.h"
#include "domain/diagnostics/Privacy.h"

#include <libtorrent/alert_types.hpp>
#include <libtorrent/session_stats.hpp>

#include <algorithm>
#include <format>
#include <sstream>

namespace wgrd::downloader {
void SwarmDiagnostics::Record_(domain::SwarmStatus& status, const libtorrent::alert& alert,
	const bool failure, const std::chrono::steady_clock::time_point now, domain::IRunLog* log) {
	std::string message;
	const auto appendError = [&message](const libtorrent::error_code& error) {
		message += std::format(" code={} category={}", error.value(), error.category().name());
	};
	if (const auto* listening = libtorrent::alert_cast<libtorrent::listen_succeeded_alert>(&alert)) {
		message = std::format("family={} socket_type={}", listening->address.is_v6() ? "IPv6" : "IPv4",
			static_cast<int>(listening->socket_type));
	} else if (const auto* listenerFailure = libtorrent::alert_cast<libtorrent::listen_failed_alert>(&alert)) {
		message = std::format("operation={} socket_type={}",
			static_cast<int>(listenerFailure->op), static_cast<int>(listenerFailure->socket_type));
		appendError(listenerFailure->error);
	} else if (const auto* disconnectedPeer = libtorrent::alert_cast<libtorrent::peer_disconnected_alert>(&alert)) {
		appendError(disconnectedPeer->error);
	} else if (const auto* peerFailure = libtorrent::alert_cast<libtorrent::peer_error_alert>(&alert)) {
		appendError(peerFailure->error);
	} else if (const auto* trackerFailure = libtorrent::alert_cast<libtorrent::tracker_error_alert>(&alert)) {
		appendError(trackerFailure->error);
	} else if (const auto* dhtFailure = libtorrent::alert_cast<libtorrent::dht_error_alert>(&alert)) {
		appendError(dhtFailure->error);
	} else if (const auto* udpFailure = libtorrent::alert_cast<libtorrent::udp_error_alert>(&alert)) {
		appendError(udpFailure->error);
	} else if (const auto* torrentFailure = libtorrent::alert_cast<libtorrent::torrent_error_alert>(&alert)) {
		appendError(torrentFailure->error);
	} else if (const auto* fileFailure = libtorrent::alert_cast<libtorrent::file_error_alert>(&alert)) {
		appendError(fileFailure->error);
	}
	const std::string category = domain::DiagnosticPrivacy::Category(alert.what());
	message = domain::DiagnosticPrivacy::Message(category, message);
	if (log != nullptr) {
		log->Write(category, message);
	}
	message = category + " " + message;
	if (status.networkEvents.size() == MAXIMUM_EVENTS) {
		status.networkEvents.erase(status.networkEvents.begin());
		++status.omittedNetworkEvents;
	}
	status.networkEvents.push_back({now, message.substr(0, MAXIMUM_MESSAGE_LENGTH), failure});
}

void SwarmDiagnostics::Observe(domain::SwarmStatus& status,
	const std::vector<libtorrent::alert*>& alerts,
	const std::chrono::steady_clock::time_point now, domain::IRunLog* log) {
	static const int DHT_NODE_METRIC = libtorrent::find_metric_idx("dht.dht_nodes");

	std::erase_if(status.dhtObservations, [now](const domain::DhtNodeObservation& observation) {
		return now - observation.observedAt > OBSERVATION_LIFETIME;
	});
	if (now - status.statisticsObservedAt > OBSERVATION_LIFETIME) {
		status.dhtStatisticsAvailable = false;
		status.dhtNodes = 0;
		status.metrics.clear();
	}

	for (const libtorrent::alert* const alert : alerts) {
		if (const auto* statistics = libtorrent::alert_cast<libtorrent::session_stats_alert>(alert)) {
			SessionMetrics::Read(status, *statistics);
			const auto counters = statistics->counters();
			if (DHT_NODE_METRIC >= 0 && DHT_NODE_METRIC < counters.size()) {
				status.dhtNodes = static_cast<std::uint64_t>(std::max<std::int64_t>(0, counters[DHT_NODE_METRIC]));
				status.dhtStatisticsAvailable = true;
				status.statisticsObservedAt = now;
			}
			continue;
		}
		if (const auto* statistics = libtorrent::alert_cast<libtorrent::dht_stats_alert>(alert)) {
			if (statistics->local_endpoint.address().is_unspecified()) {
				continue;
			}
			std::ostringstream identity;
			identity << statistics->nid;
			const std::string endpoint = std::format("[{}]:{}",
				statistics->local_endpoint.address().to_string(), statistics->local_endpoint.port());
			const auto existing = std::ranges::find(status.dhtObservations, endpoint,
				&domain::DhtNodeObservation::endpoint);
			std::uint64_t nodes = 0;
			for (const auto& bucket : statistics->routing_table) {
				nodes += static_cast<std::uint64_t>(std::max(bucket.num_nodes, 0));
			}
			const domain::DhtNodeObservation observation{endpoint, identity.str(), nodes, now};
			if (existing != status.dhtObservations.end()) {
				*existing = observation;
			} else if (status.dhtObservations.size() < MAXIMUM_DHT_OBSERVATIONS) {
				status.dhtObservations.push_back(observation);
			}
			continue;
		}
		if (const auto* listening = libtorrent::alert_cast<libtorrent::listen_succeeded_alert>(alert)) {
			Record_(status, *alert, false, now, log);
			auto& event = listening->address.is_v4() ? status.ipv4BindEvent : status.ipv6BindEvent;
			event = status.networkEvents.back();
			continue;
		}
		if (const auto* failed = libtorrent::alert_cast<libtorrent::listen_failed_alert>(alert)) {
			Record_(status, *alert, true, now, log);
			status.lastListenFailure = status.networkEvents.back();
			if (!failed->address.is_unspecified()) {
				auto& event = failed->address.is_v4() ? status.ipv4BindEvent : status.ipv6BindEvent;
				event = status.networkEvents.back();
			}
			continue;
		}
		const bool failure = libtorrent::alert_cast<libtorrent::dht_error_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::udp_error_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::tracker_error_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::alerts_dropped_alert>(alert) != nullptr;
		const bool observation = libtorrent::alert_cast<libtorrent::dht_bootstrap_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::tracker_reply_alert>(alert) != nullptr;
		const bool transport = libtorrent::alert_cast<libtorrent::peer_connect_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::peer_disconnected_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::peer_error_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::peer_blocked_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::add_torrent_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::torrent_removed_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::torrent_finished_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::torrent_paused_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::torrent_resumed_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::state_changed_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::metadata_received_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::metadata_failed_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::torrent_error_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::file_error_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::hash_failed_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::portmap_error_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::portmap_alert>(alert) != nullptr
			|| libtorrent::alert_cast<libtorrent::external_ip_alert>(alert) != nullptr;
		if (failure || observation || transport) {
			Record_(status, *alert, failure || static_cast<bool>(alert->category() & libtorrent::alert_category::error), now, log);
		}
	}
}
}
