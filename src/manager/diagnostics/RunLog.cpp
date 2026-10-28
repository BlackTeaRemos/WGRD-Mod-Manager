#include "manager/diagnostics/RunLog.h"

#include "domain/BuildInfo.h"
#include "domain/diagnostics/Privacy.h"
#include <random>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <system_error>
#include <utility>

namespace wgrd::manager {
std::string RunLog::CreateToken_() {
	std::random_device random;
	return std::format("{:08x}{:08x}{:08x}{:08x}", random(), random(), random(), random());
}

RunLog::RunLog(const std::filesystem::path& folder)
	: _folder(folder) {
	_snapshot.maximumBytes = MAXIMUM_BYTES;
	_snapshot.runToken = CreateToken_();
	std::error_code failure;
	std::filesystem::create_directories(folder, failure);
	if (failure) {
		_snapshot.failure = failure.message();
		return;
	}
	OpenSegment_();
	Write("run_started", std::format("slots={} bytes={}", FILE_SLOTS, MAXIMUM_BYTES));
}

bool RunLog::OpenSegment_() {
	std::array<std::pair<std::filesystem::file_time_type, std::filesystem::path>, FILE_SLOTS> candidates;
	for (int slot = 0; slot < FILE_SLOTS; ++slot) {
		const auto path = _folder / std::format("run-{}.jsonl", slot);
		std::error_code failure;
		const auto written = std::filesystem::last_write_time(path, failure);
		candidates[static_cast<std::size_t>(slot)] = {
			failure ? std::filesystem::file_time_type::min() : written, path
		};
	}
	std::ranges::sort(candidates, [](const auto& first, const auto& second) {
		return first.first < second.first;
	});
	for (const auto& candidate : candidates) {
		const HANDLE opened = CreateFileW(candidate.second.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
			nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (opened == INVALID_HANDLE_VALUE) {
			_snapshot.failure = std::system_category().message(static_cast<int>(GetLastError()));
			continue;
		}
		if (_file != INVALID_HANDLE_VALUE) {
			CloseHandle(_file);
		}
		_file = opened;
		_snapshot.path = candidate.second;
		_snapshot.bytesWritten = 0;
		++_snapshot.segmentsWritten;
		_snapshot.failure.clear();
		const nlohmann::json header = {{"run", _snapshot.runToken}, {"category", "segment_started"},
			{"version", domain::DiagnosticPrivacy::Message("application_version", domain::build::VERSION)},
			{"commit", domain::DiagnosticPrivacy::Message("application_commit", domain::build::COMMIT)}};
		return Append_(header.dump() + "\n");
	}
	return false;
}

RunLog::~RunLog() {
	Write("run_closed", "Logger destroyed");
	if (_file != INVALID_HANDLE_VALUE) {
		CloseHandle(_file);
	}
}

bool RunLog::Append_(const std::string& line) {
	DWORD written = 0;
	if (WriteFile(_file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr) == FALSE) {
		_snapshot.failure = std::system_category().message(static_cast<int>(GetLastError()));
		CloseHandle(_file);
		_file = INVALID_HANDLE_VALUE;
		return false;
	}
	_snapshot.bytesWritten += written;
	if (written != line.size()) {
		_snapshot.failure = "Incomplete log write";
		CloseHandle(_file);
		_file = INVALID_HANDLE_VALUE;
		return false;
	}
	return true;
}

void RunLog::Write(const std::string_view category, const std::string_view message) {
	std::lock_guard lock(_guard);
	const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now() - _started).count();
	const nlohmann::json record = {
		{"run", _snapshot.runToken}, {"elapsed_ms", elapsed}, {"sequence", ++_sequence},
		{"category", domain::DiagnosticPrivacy::Category(category)},
		{"message", domain::DiagnosticPrivacy::Message(category, message).substr(0, MAXIMUM_MESSAGE)},
		{"truncated", message.size() > MAXIMUM_MESSAGE}
	};
	const std::string line = record.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
	if (_snapshot.recentLines.size() == MAXIMUM_LINES) {
		_snapshot.recentLines.erase(_snapshot.recentLines.begin());
	}
	_snapshot.recentLines.push_back(line);
	if (_file == INVALID_HANDLE_VALUE || _snapshot.capacityReached) {
		return;
	}
	if (_snapshot.bytesWritten + line.size() > MAXIMUM_BYTES - 512 && !OpenSegment_()) {
		_snapshot.capacityReached = true;
		const std::string notice = nlohmann::json({{"run", _snapshot.runToken}, {"category", "log_capacity_reached"}}).dump() + "\n";
		if (_file != INVALID_HANDLE_VALUE) {
			Append_(notice);
		}
		return;
	}
	Append_(line);
}

domain::LogSnapshot RunLog::Snapshot() const {
	std::lock_guard lock(_guard);
	return _snapshot;
}
}
