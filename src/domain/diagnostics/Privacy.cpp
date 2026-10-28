#include "domain/diagnostics/Privacy.h"

#include <algorithm>
#include <array>
#include <regex>

namespace wgrd::domain {
std::string DiagnosticPrivacy::Category(std::string_view category) {
	static constexpr auto ALLOWED = std::to_array<std::string_view>({
		"run_started", "run_closed", "application_version", "application_commit", "game_selected",
		"transport_version", "bootstrap_nodes", "listen_interfaces", "dht", "local_discovery",
		"upnp", "natpmp", "incoming_tcp", "outgoing_tcp", "incoming_utp", "outgoing_utp",
		"connection_limit", "outgoing_interfaces", "proxy_type", "transport_snapshot", "dht_endpoint",
		"torrent_snapshot", "torrent_snapshot_omitted", "runtime_state", "window_snapshot",
		"seeding_snapshot", "install_snapshot", "gossip_snapshot", "startup_failed", "startup_complete",
		"startup_stage", "render_backend", "run_returned", "exit_requested", "exit_confirmed",
		"background_requested", "listen_succeeded", "listen_failed", "dht_error", "udp_error",
		"tracker_error", "alerts_dropped", "dht_bootstrap", "tracker_reply", "peer_connect",
		"peer_disconnected", "peer_error", "peer_blocked", "add_torrent", "torrent_removed",
		"torrent_finished", "torrent_paused", "torrent_resumed", "state_changed", "metadata_received",
		"metadata_failed", "torrent_error", "file_error", "hash_failed", "portmap_error",
		"portmap", "external_ip"
	});
	if (category.ends_with("_alert")) {
		category.remove_suffix(6);
	}
	return std::ranges::find(ALLOWED, category) != ALLOWED.end() ? std::string(category) : "other";
}

std::string DiagnosticPrivacy::Message(const std::string_view category, const std::string_view message) {
	const std::string safeCategory = Category(category);
	if (safeCategory == "other") {
		return "Details withheld";
	}
	const std::string input(message.substr(0, 16384));
	if (safeCategory == "application_version" || safeCategory == "transport_version") {
		static const std::regex VERSION(R"([0-9]{1,4}([.][0-9]{1,4}){1,3})");
		return std::regex_match(input, VERSION) ? input : "Details withheld";
	}
	if (safeCategory == "application_commit") {
		static const std::regex COMMIT(R"([a-fA-F0-9]{7,40}(-dirty)?)");
		return std::regex_match(input, COMMIT) ? input : "Details withheld";
	}
	static constexpr auto SETTINGS = std::to_array<std::string_view>({
		"game_selected", "dht", "local_discovery", "upnp", "natpmp", "incoming_tcp",
		"outgoing_tcp", "incoming_utp", "outgoing_utp", "connection_limit", "proxy_type",
		"run_returned", "torrent_snapshot_omitted"
	});
	static const std::regex NUMBER(R"(-?[0-9]{1,20}|true|false)");
	if (std::ranges::find(SETTINGS, safeCategory) != SETTINGS.end()) {
		return std::regex_match(input, NUMBER) ? input : "Details withheld";
	}
	static constexpr auto FIELDS = std::to_array<std::string_view>({
		"slots", "bytes", "code", "operation", "socket_type", "routing_entries",
		"dht_running", "statistics_available", "dht_nodes", "state", "progress_ppm",
		"peers", "seeds", "wanted_bytes", "completed_bytes", "download_rate", "upload_rate",
		"visible", "tray_registered", "seeding_enabled", "seed_entries", "install_phase",
		"width", "height", "enabled", "entries", "uploaded_bytes", "phase", "fetched_bytes",
		"remote_bytes", "pending_writes", "running", "control_valid", "control_peers",
		"offers_in", "records_in", "rejected",
		"dht.dht_messages_in", "dht.dht_messages_out", "dht.dht_messages_in_dropped",
		"dht.dht_messages_out_dropped", "dht.dht_bytes_in", "dht.dht_bytes_out", "dht.dht_node_cache",
		"peer.num_peers_connected", "peer.num_tcp_peers", "peer.num_utp_peers", "peer.connection_attempts",
		"peer.connect_timeouts", "peer.connrefused_peers", "peer.unreachable_peers", "peer.no_access_peers",
		"peer.num_banned_peers", "net.sent_payload_bytes", "net.recv_payload_bytes",
		"net.has_incoming_connections", "ses.num_seeding_torrents", "ses.num_downloading_torrents",
		"ses.num_error_torrents"
	});
	static const std::regex FIELD(R"((^| )([a-z][a-z0-9_.]*)=(-?[0-9]{1,20}|true|false|IPv4|IPv6|system|generic|libtorrent|http|asio[.]misc)($|(?= )))");
	std::string result;
	for (std::sregex_iterator entry(input.begin(), input.end(), FIELD), end; entry != end; ++entry) {
		const std::string key = (*entry)[2].str();
		const std::string value = (*entry)[3].str();
		const bool number = std::ranges::find(FIELDS, key) != FIELDS.end() && std::regex_match(value, NUMBER);
		const bool family = key == "family" && (value == "IPv4" || value == "IPv6");
		const bool errorCategory = key == "category" && (value == "system" || value == "generic"
			|| value == "libtorrent" || value == "http" || value == "asio.misc");
		if (number || family || errorCategory) {
			if (!result.empty()) {
				result += " ";
			}
			result += key + "=" + value;
		}
	}
	return result.empty() ? "Details withheld" : result;
}

std::string DiagnosticPrivacy::AddressFamily(const std::string_view endpoint) {
	const std::size_t end = endpoint.find(']');
	const std::size_t colon = endpoint.find(':');
	return end != std::string_view::npos && colon < end ? "IPv6" : "IPv4";
}
}
