#include "downloader/transfer/TorrentSession.h"

#include "downloader/storage/InstalledFolderStorage.h"
#include "downloader/transfer/SessionSettings.h"

#include <libtorrent/session.hpp>
#include <libtorrent/session_params.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/version.hpp>
#include <optional>
#include <utility>

namespace wgrd::downloader {
TorrentSession::TorrentSession(
	std::filesystem::path savePath,
	std::string listenInterfaces,
	const bool discovery,
	domain::IRunLog* diagnosticLog
)
	: _diagnosticLog(diagnosticLog)
	, _locator()
	, _stamps(savePath / TORRENT_CACHE_FOLDER)
	, _torrents(savePath / TORRENT_CACHE_FOLDER)
	, _exchange(nullptr)
	, _session(nullptr)
	, _control(nullptr)
	, _savePath(std::move(savePath))
	, _status()
	, _gossip()
	, _dialer()
	, _lastNeighbourDial()
	, _lastStatusPoll()
	, _lastPeerError()
	, _lastTransferFailure()
	, _roster()
	, _entriesView()
	, _enabled(true)
	, _fetchState()
	, _present() {
	libtorrent::session_params parameters(SessionSettings::Build(listenInterfaces, discovery));

	parameters.disk_io_constructor = [this](
		libtorrent::io_context& context,
		const libtorrent::settings_interface&,
		libtorrent::counters&
	) -> std::unique_ptr<libtorrent::disk_interface> {
				return std::make_unique<InstalledFolderStorage>(
					_locator,
					context,
					_faults,
					_attestations,
					_backlog,
					_handles
				);
			};

	_session = std::make_unique<libtorrent::session>(std::move(parameters));

	_status.transportVersion = libtorrent::version();
	_status.bootstrapNodes = _session->get_settings().get_str(libtorrent::settings_pack::dht_bootstrap_nodes);
	const auto settings = _session->get_settings();
	_status.transportProperties = {
		{"dht", std::to_string(settings.get_bool(libtorrent::settings_pack::enable_dht))},
		{"local_discovery", std::to_string(settings.get_bool(libtorrent::settings_pack::enable_lsd))},
		{"upnp", std::to_string(settings.get_bool(libtorrent::settings_pack::enable_upnp))},
		{"natpmp", std::to_string(settings.get_bool(libtorrent::settings_pack::enable_natpmp))},
		{"incoming_tcp", std::to_string(settings.get_bool(libtorrent::settings_pack::enable_incoming_tcp))},
		{"outgoing_tcp", std::to_string(settings.get_bool(libtorrent::settings_pack::enable_outgoing_tcp))},
		{"incoming_utp", std::to_string(settings.get_bool(libtorrent::settings_pack::enable_incoming_utp))},
		{"outgoing_utp", std::to_string(settings.get_bool(libtorrent::settings_pack::enable_outgoing_utp))},
		{"connection_limit", std::to_string(settings.get_int(libtorrent::settings_pack::connections_limit))},
		{"outgoing_interfaces", settings.get_str(libtorrent::settings_pack::outgoing_interfaces)},
		{"proxy_type", std::to_string(settings.get_int(libtorrent::settings_pack::proxy_type))}
	};
	if (_diagnosticLog != nullptr) {
		_diagnosticLog->Write("transport_version", _status.transportVersion);
		_diagnosticLog->Write("bootstrap_nodes", _status.bootstrapNodes);
		_diagnosticLog->Write("listen_interfaces", listenInterfaces);
		for (const auto& [property, value] : _status.transportProperties) {
			_diagnosticLog->Write(property, value);
		}
	}
	_status.running = true;
	_status.listenInterface = listenInterfaces;

	_session->post_dht_stats();
	_session->post_session_stats();
}

TorrentSession::~TorrentSession() = default;

void TorrentSession::RestoreSeedingPreference(std::filesystem::path folder) {
	_seedingSwitch.UseFolder(std::move(folder));

	const std::optional<bool> stored = _seedingSwitch.Load();
	if (!stored.has_value()) {
		return;
	}

	_enabled = *stored;
}

void TorrentSession::UseTorrentCache(std::filesystem::path folder) {
	_stamps.UseFolder(folder);
	_torrents = TorrentCache(std::move(folder));
}

const domain::SwarmStatus& TorrentSession::Status() const {
	return _status;
}

}
