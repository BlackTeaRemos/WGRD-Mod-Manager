#include "downloader/transfer/diagnostics/Metrics.h"

#include <libtorrent/alert_types.hpp>
#include <libtorrent/session_stats.hpp>

#include <array>
#include <string_view>

namespace wgrd::downloader {
void SessionMetrics::Read(domain::SwarmStatus& status, const libtorrent::session_stats_alert& alert) {
	static constexpr std::array<std::string_view, 22> NAMES = {
		"dht.dht_messages_in", "dht.dht_messages_out",
		"dht.dht_messages_in_dropped", "dht.dht_messages_out_dropped",
		"dht.dht_bytes_in", "dht.dht_bytes_out", "dht.dht_node_cache",
		"peer.num_peers_connected", "peer.num_tcp_peers", "peer.num_utp_peers",
		"peer.connection_attempts", "peer.connect_timeouts", "peer.connrefused_peers",
		"peer.unreachable_peers", "peer.no_access_peers", "peer.num_banned_peers",
		"net.sent_payload_bytes", "net.recv_payload_bytes", "net.has_incoming_connections",
		"ses.num_seeding_torrents", "ses.num_downloading_torrents", "ses.num_error_torrents"
	};
	static const auto INDICES = [] {
		std::array<int, NAMES.size()> indices{};
		for (std::size_t metric = 0; metric < NAMES.size(); ++metric) {
			indices[metric] = libtorrent::find_metric_idx(NAMES[metric]);
		}
		return indices;
	}();
	status.metrics.clear();
	const auto counters = alert.counters();
	for (std::size_t metric = 0; metric < NAMES.size(); ++metric) {
		const int index = INDICES[metric];
		if (index >= 0 && index < counters.size()) {
			status.metrics.emplace(std::string(NAMES[metric]), counters[index]);
		}
	}
}
}
