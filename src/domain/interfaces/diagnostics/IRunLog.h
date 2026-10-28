#pragma once

#include "domain/types/diagnostics/LogSnapshot.h"

#include <string_view>

namespace wgrd::domain {
class IRunLog {
public:
	virtual ~IRunLog() = 0;
	virtual void Write(std::string_view category, std::string_view message) = 0;
	[[nodiscard]] virtual LogSnapshot Snapshot() const = 0;
};

inline IRunLog::~IRunLog() = default;
}
