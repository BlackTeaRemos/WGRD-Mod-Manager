#include "downloader/transfer/TorrentSession.h"

#include <libtorrent/session.hpp>
#include <libtorrent/torrent_status.hpp>

#include <algorithm>
#include <format>
#include <sstream>

namespace wgrd::downloader {
void TorrentSession::LogSnapshot_() {
	if (_diagnosticLog == nullptr) {
		return;
	}
	std::string summary = "dht_running=" + std::to_string(_status.dhtRunning)
		+ " statistics_available=" + std::to_string(_status.dhtStatisticsAvailable)
		+ " dht_nodes=" + std::to_string(_status.dhtNodes);
	for (const auto& [name, value] : _status.metrics) {
		summary += " " + name + "=" + std::to_string(value);
	}
	_diagnosticLog->Write("transport_snapshot", summary);
	for (const auto& observation : _status.dhtObservations) {
		_diagnosticLog->Write("dht_endpoint", std::format("endpoint={} node={} routing_entries={}",
			observation.endpoint, observation.nodeId, observation.nodes));
	}
	const auto torrents = _session->get_torrents();
	constexpr std::size_t SNAPSHOT_LIMIT = 32;
	const std::size_t count = std::min(torrents.size(), SNAPSHOT_LIMIT);
	for (std::size_t torrentIndex = 0; torrentIndex < count; ++torrentIndex) {
		const std::size_t position = (_diagnosticTorrentOffset + torrentIndex) % torrents.size();
		if (!torrents[position].is_valid()) {
			continue;
		}
		const auto status = torrents[position].status();
		std::ostringstream identity;
		if (status.info_hashes.has_v2()) {
			identity << status.info_hashes.v2;
		} else {
			identity << status.info_hashes.v1;
		}
		_diagnosticLog->Write("torrent_snapshot", std::format(
			"hash={} name={} state={} progress_ppm={} peers={} seeds={} wanted_bytes={} completed_bytes={} download_rate={} upload_rate={} error={}",
			identity.str(), status.name, static_cast<int>(status.state), status.progress_ppm,
			status.num_peers, status.num_seeds, status.total_wanted, status.total_wanted_done,
			status.download_payload_rate, status.upload_payload_rate, status.errc.message()));
	}
	if (!torrents.empty()) {
		_diagnosticTorrentOffset = (_diagnosticTorrentOffset + count) % torrents.size();
	}
	if (torrents.size() > count) {
		_diagnosticLog->Write("torrent_snapshot_omitted", std::to_string(torrents.size() - count));
	}
}
}
