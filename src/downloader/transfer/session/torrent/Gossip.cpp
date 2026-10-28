#include "downloader/transfer/TorrentSession.h"

#include "downloader/announce/gossip/Plugin.h"
#include "downloader/transfer/ControlSwarmStarter.h"

#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_info.hpp>
#include <optional>
#include <utility>

namespace wgrd::downloader {
void TorrentSession::StartGossip(
	domain::IAnnounceCatalogue& catalogue,
	domain::IAnnounceReceiver& receiver,
	const std::filesystem::path& dataDirectory
) {
	if (_session == nullptr || _exchange != nullptr) {
		return;
	}

	_exchange = std::make_unique<AnnounceExchange>(catalogue, receiver);
	_session->add_extension(std::make_shared<AnnounceGossipPlugin>(*_exchange));

	std::optional<PreparedControlTorrent> prepared =
			ControlSwarmStarter::Prepare(_locator, dataDirectory);

	if (!prepared.has_value()) {
		return;
	}

	_exchange->UseControlHashes(prepared->parameters.ti->info_hashes());

	libtorrent::error_code adding;
	libtorrent::torrent_handle handle =
			_session->add_torrent(std::move(prepared->parameters), adding);

	if (adding || !handle.is_valid()) {
		return;
	}

	if (prepared->hasV2) {
		_present.Record(prepared->infoHash);
	}

	_control = std::make_unique<libtorrent::torrent_handle>(std::move(handle));
	_gossip.running = true;
}

const domain::GossipStatus& TorrentSession::Gossip() const {
	return _gossip;
}

void TorrentSession::DialNeighbours_(libtorrent::torrent_handle& handle) {
	_dialer.DialNeighbours(handle, _session->listen_port());
}

void TorrentSession::DialLoopbackNeighbours_() {
	const auto now = std::chrono::steady_clock::now();
	if (now - _lastNeighbourDial < NEIGHBOUR_DIAL_INTERVAL) {
		return;
	}

	_lastNeighbourDial = now;

	if (_control != nullptr && _controlPeers == 0) {
		DialNeighbours_(*_control);
	}

	for (const SeedHandleView& view : _roster.Handles()) {
		if (view.peers == 0 && view.handle != nullptr) {
			DialNeighbours_(*view.handle);
		}
	}

	std::optional<libtorrent::torrent_handle> active = _fetchState.Active();

	if (active.has_value()) {
		_dialer.DialManual(*active);
		DialNeighbours_(*active);
	}
}

bool TorrentSession::AddGossipPeer(const std::string_view address, std::uint16_t port) {
	if (!_dialer.AddManualPeer(address, port)) {
		return false;
	}

	if (_control != nullptr) {
		_dialer.DialManual(*_control);
	}

	for (const SeedHandleView& view : _roster.Handles()) {
		if (view.handle != nullptr) {
			_dialer.DialManual(*view.handle);
		}
	}

	std::optional<libtorrent::torrent_handle> active = _fetchState.Active();

	if (active.has_value()) {
		_dialer.DialManual(*active);
	}

	return true;
}

void TorrentSession::RequestGossipRefresh() {
	if (_exchange == nullptr) {
		return;
	}

	_exchange->RequestRefresh();
}

void TorrentSession::AdoptGossipPeers() {
	if (_exchange == nullptr) {
		return;
	}

	_exchange->UseListenPort(ListenPort());

	for (const auto& peer : _exchange->TakeNotedPeers()) {
		const bool added = AddGossipPeer(peer.first, peer.second);
		(void)added;
	}
}

std::uint16_t TorrentSession::ListenPort() const {
	return _session->listen_port();
}

void TorrentSession::ConnectLocalPeer(const std::uint16_t port) {
	std::optional<libtorrent::torrent_handle> active = _fetchState.Active();

	if (!active.has_value() || !active->is_valid()) {
		return;
	}

	active->connect_peer(libtorrent::tcp::endpoint(
			libtorrent::make_address_v4("127.0.0.1"),
			port
		)
	);
}

}
