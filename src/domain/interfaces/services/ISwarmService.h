#pragma once

#include "domain/types/network/SwarmStatus.h"

namespace wgrd::domain {

class ISwarmService {
public:
	virtual ~ISwarmService() = 0;

	[[nodiscard]] virtual const SwarmStatus& Status() const = 0;

	virtual void Poll() = 0;

	[[nodiscard]] virtual std::int64_t LinkBudget() const = 0;

	virtual void SetLinkBudget(std::int64_t bytesPerSecond) = 0;
};

inline ISwarmService::~ISwarmService() = default;
}
