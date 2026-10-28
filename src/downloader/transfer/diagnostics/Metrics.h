#pragma once

#include "domain/types/network/SwarmStatus.h"

#include <libtorrent/alert_types.hpp>

namespace wgrd::downloader {
class SessionMetrics {
public:
	static void Read(domain::SwarmStatus& status, const libtorrent::session_stats_alert& alert);
};
}
