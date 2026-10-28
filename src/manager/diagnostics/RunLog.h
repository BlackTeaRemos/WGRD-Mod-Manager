#pragma once

#include "domain/interfaces/diagnostics/IRunLog.h"

#include <windows.h>

#include <chrono>
#include <mutex>

namespace wgrd::manager {
class RunLog final : public domain::IRunLog {
public:
	explicit RunLog(const std::filesystem::path& folder);
	~RunLog() override;
	RunLog(const RunLog&) = delete;
	RunLog& operator=(const RunLog&) = delete;

	void Write(std::string_view category, std::string_view message) override;
	[[nodiscard]] domain::LogSnapshot Snapshot() const override;

private:
	static constexpr std::uint64_t MAXIMUM_BYTES = 2 * 1024 * 1024;
	static constexpr std::size_t MAXIMUM_LINES = 64;
	static constexpr std::size_t MAXIMUM_MESSAGE = 4096;
	static constexpr int FILE_SLOTS = 8;
	[[nodiscard]] static std::string CreateToken_();
	bool Append_(const std::string& line);
	bool OpenSegment_();

	mutable std::mutex _guard;
	std::filesystem::path _folder;
	HANDLE _file = INVALID_HANDLE_VALUE;
	domain::LogSnapshot _snapshot;
	std::uint64_t _sequence = 0;
	std::chrono::steady_clock::time_point _started = std::chrono::steady_clock::now();
};
}
