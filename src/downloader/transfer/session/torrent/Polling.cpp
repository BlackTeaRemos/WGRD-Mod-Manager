#include "downloader/transfer/TorrentSession.h"

#include "downloader/transfer/AlertRouter.h"
#include "downloader/transfer/FetchRefresher.h"
#include "downloader/transfer/diagnostics/SwarmDiagnostics.h"

#include <libtorrent/session.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_status.hpp>
#include <optional>

namespace wgrd::downloader {
void TorrentSession::AccumulateRates_(const int downloadRate, const int uploadRate) {
	_pendingDownloadRate += downloadRate < 0 ? 0 : downloadRate;
	_pendingUploadRate += uploadRate < 0 ? 0 : uploadRate;
}

void TorrentSession::Poll() {
	if (_session == nullptr) {
		return;
	}

	std::vector<libtorrent::alert*> alerts;
	_session->pop_alerts(&alerts);

	const AlertOutcome outcome = AlertRouter::Route(alerts, _fetchState);

	SwarmDiagnostics::Observe(_status, alerts, std::chrono::steady_clock::now(), _diagnosticLog);

	_status.trackerReplies += outcome.trackerReplies;
	_status.trackerPeers += outcome.trackerPeers;
	_status.trackerFailures += outcome.trackerFailures;

	if (outcome.lastTrackerError.has_value()) {
		_status.lastTrackerError = *outcome.lastTrackerError;
	}

	if (outcome.clearDestinations) {
		_locator.ClearDestinations();
	}

	if (outcome.lastPeerError.has_value()) {
		_lastPeerError = *outcome.lastPeerError;
	}

	if (outcome.lastTransferFailure.has_value()) {
		_lastTransferFailure = *outcome.lastTransferFailure;
	}

	if (_exchange != nullptr) {
		const bool running = _gossip.running;
		_gossip = _exchange->Snapshot();
		_gossip.running = running;
		_gossip.neighbourDials = _dialer.NeighbourDials();
		_gossip.lastPeerError = _lastPeerError;
		_gossip.controlValid = _control != nullptr && _control->is_valid();
		_gossip.controlPeers = _controlPeers;
		_gossip.controlState = _controlState;
	}

	const auto now = std::chrono::steady_clock::now();
	if (now - _lastStatusPoll < STATUS_POLL_INTERVAL) {
		return;
	}

	_lastStatusPoll = now;

	_pendingDownloadRate = 0;
	_pendingUploadRate = 0;

	_status.dhtRunning = _session->is_dht_running();
	_status.listenPort = static_cast<std::uint32_t>(_session->listen_port());

	if (_exchange != nullptr) {
		AdoptGossipPeers();
		DialLoopbackNeighbours_();

		if (_gossip.controlValid) {
			const libtorrent::torrent_status controlStatus = _control->status();

			AccumulateRates_(controlStatus.download_payload_rate, controlStatus.upload_payload_rate);

			_controlPeers = static_cast<std::uint32_t>(controlStatus.num_peers);
			_controlState = static_cast<std::uint32_t>(controlStatus.state);

			_gossip.controlPeers = _controlPeers;
			_gossip.controlState = _controlState;
		}
	}

	RefreshEntries_();

	const std::optional<FetchRates> fetchRates =
			FetchRefresher::Refresh(_fetchState, _backlog.Pending());
	if (fetchRates.has_value()) {
		AccumulateRates_(fetchRates->downloadRate, fetchRates->uploadRate);
	}

	_status.downloadRate = static_cast<std::uint64_t>(_pendingDownloadRate);
	_status.uploadRate = static_cast<std::uint64_t>(_pendingUploadRate);

	if (_diagnosticLog != nullptr && now - _lastDiagnosticSnapshot >= std::chrono::seconds(30)) {
		_lastDiagnosticSnapshot = now;
		LogSnapshot_();
	}
	_session->post_dht_stats();
	_session->post_session_stats();
}
}
