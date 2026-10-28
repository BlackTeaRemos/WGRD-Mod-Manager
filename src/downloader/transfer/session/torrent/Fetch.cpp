#include "downloader/transfer/TorrentSession.h"

#include "downloader/transfer/TrackerList.h"

#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <optional>
#include <set>
#include <system_error>
#include <utility>

namespace wgrd::downloader {
std::expected<void, domain::FetchError> TorrentSession::Begin(
	std::string identifier,
	const domain::ChunkDigest& infoHash,
	const std::filesystem::path& stagingFolder,
	const std::vector<std::string>& wantedFiles,
	const std::vector<domain::ChunkDestination>& destinations,
	const bool verifyExisting
) {
	if (_fetchState.Snapshot().Busy()) {
		return std::unexpected(domain::FetchError::Busy);
	}

	if (wantedFiles.empty()) {
		return std::unexpected(domain::FetchError::NothingWanted);
	}

	if (_present.Contains(infoHash.ToHex())) {
		return std::unexpected(domain::FetchError::AlreadyPresent);
	}

	Cancel();

	std::set<std::string> wanted;
	for (const std::string& fileName : wantedFiles) {
		wanted.insert(fileName);
	}

	if (!_fetchState.Reserve(std::move(identifier), stagingFolder, std::move(wanted))) {
		return std::unexpected(domain::FetchError::Busy);
	}

	if (_fetchState.AbandonPendingClear()) {
		_locator.ClearDestinations();
	}

	for (const domain::ChunkDestination& destination : destinations) {
		const bool registered = _locator.RegisterDestination(
			destination.chunkFileName,
			destination.file,
			destination.offset,
			destination.length
		);

		if (!registered) {
			_locator.ClearDestinations();
			_fetchState.Release();
			return std::unexpected(domain::FetchError::DestinationRejected);
		}
	}

	_locator.SetFetchStaging(stagingFolder);
	_locator.SetVerifyExisting(verifyExisting);

	const std::string magnet = "magnet:?xt=urn:btmh:1220" + infoHash.ToHex();

	libtorrent::error_code parsing;
	libtorrent::add_torrent_params parameters = libtorrent::parse_magnet_uri(magnet, parsing);

	if (parsing) {
		_locator.ClearDestinations();
		_fetchState.Release();
		return std::unexpected(domain::FetchError::MagnetRejected);
	}

	std::error_code creating;
	std::filesystem::create_directories(stagingFolder, creating);

	parameters.save_path = stagingFolder.string();

	TrackerList::Apply(parameters);

	parameters.flags |= libtorrent::torrent_flags::default_dont_download;
	parameters.flags |= libtorrent::torrent_flags::duplicate_is_error;
	parameters.flags &= ~libtorrent::torrent_flags::paused;
	parameters.flags &= ~libtorrent::torrent_flags::auto_managed;

	libtorrent::error_code adding;
	libtorrent::torrent_handle handle = _session->add_torrent(std::move(parameters), adding);

	if (adding || !handle.is_valid()) {
		_locator.ClearDestinations();
		_fetchState.Release();
		return std::unexpected(domain::FetchError::SessionRejected);
	}

	CapBulkTransfer_(handle);

	_fetchState.Adopt(handle);

	_dialer.DialManual(handle);
	DialNeighbours_(handle);

	return {};
}

domain::FetchStatus TorrentSession::Fetch() const {
	return _fetchState.Snapshot();
}

void TorrentSession::Cancel() {
	const bool drained = _backlog.AwaitDrain(WRITE_DRAIN_TIMEOUT);
	(void)drained;

	_handles.Clear();

	const FetchRetirement retirement = _fetchState.Retire();

	if (retirement.toRemove.has_value() && _session != nullptr) {
		_session->remove_torrent(*retirement.toRemove);
	}

	if (retirement.clearNow) {
		_locator.ClearDestinations();
		_locator.SetFetchStaging({});
	}
}

std::size_t TorrentSession::RegisteredChunkFiles() const {
	return _locator.Count();
}

std::size_t TorrentSession::RegisteredDestinations() const {
	return _locator.DestinationCount();
}

}
