#include "downloader/transfer/TorrentSession.h"

#include <libtorrent/torrent_handle.hpp>
#include <optional>
#include <utility>

namespace wgrd::downloader {
int TorrentSession::BulkRateCeiling() const {
	if (_linkBudget <= TransferBudget::UNLIMITED) {
		return UNLIMITED_RATE;
	}

	const std::int64_t remaining = _linkBudget - CONTROL_CHANNEL_RESERVE_BYTES_PER_SECOND;

	if (remaining < MINIMUM_BULK_RATE_BYTES_PER_SECOND) {
		return MINIMUM_BULK_RATE_BYTES_PER_SECOND;
	}

	return static_cast<int>(remaining);
}

void TorrentSession::CapBulkTransfer_(libtorrent::torrent_handle& handle) const {
	if (!handle.is_valid()) {
		return;
	}

	const int ceiling = BulkRateCeiling();

	handle.set_upload_limit(ceiling);
	handle.set_download_limit(ceiling);
}

void TorrentSession::ReapplyBulkLimits_() {
	for (const SeedHandleView& view : _roster.Handles()) {
		if (view.handle != nullptr && view.handle->is_valid()) {
			CapBulkTransfer_(*view.handle);
		}
	}

	std::optional<libtorrent::torrent_handle> active = _fetchState.Active();
	if (active.has_value() && active->is_valid()) {
		CapBulkTransfer_(*active);
	}
}

void TorrentSession::RestoreTransferBudget(std::filesystem::path folder) {
	_budgetStore.UseFolder(std::move(folder));

	const std::optional<std::int64_t> stored = _budgetStore.Load();
	if (!stored.has_value()) {
		return;
	}

	_linkBudget = *stored;

	ReapplyBulkLimits_();
}

std::int64_t TorrentSession::LinkBudget() const {
	return _linkBudget;
}

void TorrentSession::SetLinkBudget(const std::int64_t bytesPerSecond) {
	if (bytesPerSecond < TransferBudget::UNLIMITED
	    || bytesPerSecond > TransferBudget::MAXIMUM_BYTES_PER_SECOND) {
		return;
	}

	_linkBudget = bytesPerSecond;

	_budgetStore.Save(bytesPerSecond);

	ReapplyBulkLimits_();
}

int TorrentSession::SeededUploadLimit(const std::string_view identifier) const {
	const std::shared_ptr<libtorrent::torrent_handle> handle = _roster.HandleFor(identifier);
	return handle != nullptr && handle->is_valid() ? handle->upload_limit() : -1;
}

int TorrentSession::SeededDownloadLimit(const std::string_view identifier) const {
	const std::shared_ptr<libtorrent::torrent_handle> handle = _roster.HandleFor(identifier);
	return handle != nullptr && handle->is_valid() ? handle->download_limit() : -1;
}

int TorrentSession::FetchUploadLimit() const {
	const std::optional<libtorrent::torrent_handle> active = _fetchState.Active();
	return active.has_value() && active->is_valid() ? active->upload_limit() : -1;
}

int TorrentSession::FetchDownloadLimit() const {
	const std::optional<libtorrent::torrent_handle> active = _fetchState.Active();
	return active.has_value() && active->is_valid() ? active->download_limit() : -1;
}

int TorrentSession::ControlUploadLimit() const {
	return _control != nullptr && _control->is_valid() ? _control->upload_limit() : -1;
}

int TorrentSession::ControlDownloadLimit() const {
	return _control != nullptr && _control->is_valid() ? _control->download_limit() : -1;
}

}
