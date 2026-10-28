#include "downloader/transfer/TorrentSession.h"

#include "downloader/transfer/SeedTorrentAssembler.h"
#include "domain/types/content/ChunkFileNaming.h"

#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_status.hpp>
#include <optional>
#include <utility>

namespace wgrd::downloader {
bool TorrentSession::Enabled() const {
	return _enabled;
}

void TorrentSession::SetEnabled(const bool enabled) {
	_enabled = enabled;

	_seedingSwitch.Save(enabled);

	if (_session == nullptr) {
		return;
	}

	for (const SeedHandleView& view : _roster.Handles()) {
		if (view.handle == nullptr || !view.handle->is_valid()) {
			continue;
		}

		if (enabled) {
			view.handle->resume();
		} else {
			view.handle->pause();
		}
	}
}

std::expected<domain::SeedEntry, domain::SeedError> TorrentSession::Announce(
	const domain::ModManifest& manifest,
	const std::filesystem::path& modFolder,
	const std::filesystem::path& sealedManifestPath
) {
	if (!_enabled) {
		return std::unexpected(domain::SeedError::Disabled);
	}

	const std::string identifier = manifest.Identifier();

	if (_roster.Contains(identifier)) {
		return std::unexpected(domain::SeedError::AlreadySeeding);
	}

	_locator.Register(manifest, modFolder);

	const std::string stampKey = sealedManifestPath.stem().string();
	const std::string stamp = ModFolderStamp::Compute(manifest, modFolder);
	const std::optional<std::string> storedStamp = _stamps.Load(stampKey);

	if (storedStamp.has_value() && *storedStamp == stamp) {
		_attestations.Mark(manifest.TorrentName());
	} else {
		_attestations.Forget(manifest.TorrentName());

		const bool stamped = _stamps.Save(stampKey, stamp);
		(void)stamped;
	}

	std::optional<PreparedSeedTorrent> prepared = SeedTorrentAssembler::Prepare(
		_torrents,
		manifest,
		modFolder,
		sealedManifestPath,
		_savePath
	);

	if (!prepared.has_value()) {
		_locator.Forget(manifest, modFolder);
		return std::unexpected(domain::SeedError::TorrentBuildFailed);
	}

	const bool sealedRegistered = _locator.RegisterFile(
		manifest.TorrentName() + "/" + std::string(domain::ChunkFileNaming::MANIFEST_FILE),
		sealedManifestPath,
		0,
		prepared->sealedBytes
	);

	if (!sealedRegistered) {
		_locator.Forget(manifest, modFolder);
		return std::unexpected(domain::SeedError::TorrentBuildFailed);
	}

	libtorrent::error_code adding;
	libtorrent::torrent_handle handle =
			_session->add_torrent(std::move(prepared->parameters), adding);

	if (adding || !handle.is_valid()) {
		_locator.Forget(manifest, modFolder);
		return std::unexpected(domain::SeedError::SessionRejected);
	}

	CapBulkTransfer_(handle);

	auto shared = std::make_shared<libtorrent::torrent_handle>(std::move(handle));

	const domain::SeedEntry entry{
		identifier, manifest.ModName(), manifest.Version(), prepared->payloadBytes, manifest.ChunkCount(), prepared->infoHash, false, 0, 0
	};

	if (!_roster.Add(SeededTorrent{identifier, shared, manifest, modFolder}, entry)) {
		_session->remove_torrent(*shared);
		_locator.Forget(manifest, modFolder);
		return std::unexpected(domain::SeedError::AlreadySeeding);
	}

	_present.Record(prepared->infoHash);

	_dialer.DialManual(*shared);
	DialNeighbours_(*shared);

	return entry;
}

void TorrentSession::PrepareSeed(
	const domain::ModManifest& manifest,
	const std::filesystem::path& modFolder,
	const std::filesystem::path& sealedManifestPath
) {
	const std::optional<PreparedSeedTorrent> warmed = SeedTorrentAssembler::Prepare(
		_torrents,
		manifest,
		modFolder,
		sealedManifestPath,
		_savePath
	);

	(void)warmed;
}

void TorrentSession::AttestContent(
	const domain::ModManifest& manifest,
	const std::filesystem::path& modFolder,
	const std::filesystem::path& sealedManifestPath
) {
	const std::string stampKey = sealedManifestPath.stem().string();
	const std::string stamp = ModFolderStamp::Compute(manifest, modFolder);

	if (!_stamps.Save(stampKey, stamp)) {
		return;
	}

	_attestations.Mark(manifest.TorrentName());
}

bool TorrentSession::StopSeeding(std::string_view identifier) {
	const std::optional<RemovedSeed> removed = _roster.Remove(identifier);

	if (!removed.has_value()) {
		return false;
	}

	if (_session != nullptr && removed->handle != nullptr && removed->handle->is_valid()) {
		_session->remove_torrent(*removed->handle);
	}

	_locator.Forget(removed->manifest, removed->modFolder);
	_attestations.Forget(removed->manifest.TorrentName());

	if (!removed->infoHash.empty()) {
		_present.Forget(removed->infoHash);
	}

	return true;
}

const std::vector<domain::SeedEntry>& TorrentSession::Entries() const {
	_entriesView = _roster.Snapshot();
	return _entriesView;
}

std::uint64_t TorrentSession::UploadedBytes() const {
	return _roster.UploadedBytes();
}

void TorrentSession::RefreshEntries_() {
	for (const SeedHandleView& view : _roster.Handles()) {
		if (view.handle == nullptr || !view.handle->is_valid()) {
			continue;
		}

		const libtorrent::torrent_status status = view.handle->status();

		AccumulateRates_(status.download_payload_rate, status.upload_payload_rate);

		_roster.Update(
			view.identifier,
			status.is_seeding,
			static_cast<std::uint32_t>(status.num_peers),
			static_cast<std::uint64_t>(status.total_upload)
		);
	}
}

}
