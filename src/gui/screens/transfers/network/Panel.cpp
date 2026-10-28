#include "gui/screens/transfers/network/Panel.h"
#include "domain/diagnostics/Privacy.h"

#include "gui/design/Primitives.h"
#include "gui/design/Tokens.h"
#include "gui/design/text/ClippedText.h"
#include "gui/screens/transfers/network/ReportText.h"

#include <algorithm>
#include <chrono>
#include <format>

namespace wgrd::gui {
float SwarmNetworkPanel::Draw(const ScreenArea& area, const float top,
	const domain::ISwarmService* swarm) {
	const float headingHeight = design::HeadingHeight(design::HeadingLevel::Minor);
	design::HeadingBar(ImVec2(area.origin.x, top), area.width, "NETWORK", design::HeadingLevel::Minor);
	float row = top + headingHeight + 6.0f;
	if (swarm == nullptr) {
		design::TextAt(ImVec2(area.origin.x + 6.0f, row), "Network unavailable", tokens::TEXT_DISABLED, 11.0f);
		return row + 22.0f;
	}

	const domain::SwarmStatus& status = swarm->Status();
	const auto now = std::chrono::steady_clock::now();
	const ImVec2 buttonSize = design::ButtonSize("Copy network report");
	if (design::Button(ImVec2(area.origin.x + area.width - buttonSize.x - 6.0f, row),
		"Copy network report", design::ButtonVariant::Neutral)) {
		const std::string report = NetworkReportText::Build(status, now);
		ImGui::SetClipboardText(report.c_str());
	}
	const std::string nodes = status.dhtStatisticsAvailable
		? std::format("{} DHT nodes", status.dhtNodes) : "DHT statistics unavailable";
	design::ClippedText::Draw(ImVec2(area.origin.x + 6.0f, row),
		std::max(0.0f, area.width - buttonSize.x - 24.0f), nodes,
		status.dhtStatisticsAvailable && status.dhtNodes > 0 ? tokens::ACCENT : tokens::SECONDARY_MUTED, 19.0f);
	row += std::max(27.0f, buttonSize.y + 6.0f);

	const std::string_view detailsLabel = _detailsExpanded ? "Hide details" : "Show details";
	const ImVec2 detailsSize = design::ButtonSize(detailsLabel);
	if (design::Button(ImVec2(area.origin.x + area.width - detailsSize.x - 6.0f, row),
		detailsLabel, design::ButtonVariant::Neutral)) {
		_detailsExpanded = !_detailsExpanded;
	}
	const auto peers = status.metrics.find("peer.num_peers_connected");
	const std::string summary = peers != status.metrics.end()
		? std::format("Connected peers {}", peers->second)
		: (status.dhtRunning ? "DHT engine running" : "DHT engine inactive");
	design::ClippedText::Draw(ImVec2(area.origin.x + 6.0f, row),
		std::max(0.0f, area.width - detailsSize.x - 24.0f), summary, tokens::SECONDARY_MUTED, 10.0f);
	row += std::max(16.0f, detailsSize.y + 6.0f);
	if (!_detailsExpanded) {
		return row + 6.0f;
	}

	const auto drawLine = [&](const std::string& value, const ImU32 color) {
		design::ClippedText::Draw(ImVec2(area.origin.x + 6.0f, row), area.width - 12.0f, value, color, 10.0f);
		row += 16.0f;
	};
	drawLine(status.dhtRunning ? "DHT engine running" : "DHT engine inactive", tokens::SECONDARY_MUTED);
	drawLine("Interface addresses redacted", tokens::TEXT_DISABLED);
	drawLine("Listener ports redacted", tokens::SECONDARY_MUTED);
	const auto drawMetric = [&](const char* key, const char* label) {
		const auto metric = status.metrics.find(key);
		if (metric != status.metrics.end()) {
			drawLine(std::format("{} {}", label, metric->second), tokens::SECONDARY_MUTED);
		}
	};
	drawMetric("dht.dht_messages_in", "DHT messages received");
	drawMetric("dht.dht_messages_out", "DHT messages sent");
	drawMetric("peer.num_peers_connected", "Connected peers");
	drawMetric("ses.num_error_torrents", "Torrent errors");
	drawLine("Last bind observations", tokens::SECONDARY);
	drawLine(status.ipv4BindEvent ? "IPv4 " + NetworkReportText::Describe(*status.ipv4BindEvent, now)
		: "IPv4 bind unreported", status.ipv4BindEvent && status.ipv4BindEvent->failure
		? tokens::WARNING_HEADING : tokens::SECONDARY_MUTED);
	drawLine(status.ipv6BindEvent ? "IPv6 " + NetworkReportText::Describe(*status.ipv6BindEvent, now)
		: "IPv6 bind unreported", status.ipv6BindEvent && status.ipv6BindEvent->failure
		? tokens::WARNING_HEADING : tokens::SECONDARY_MUTED);
	if (status.lastListenFailure) {
		drawLine("Last bind failure", tokens::SECONDARY);
		drawLine(NetworkReportText::Describe(*status.lastListenFailure, now), tokens::WARNING_HEADING);
	}
	drawLine("Current reachability unverified", tokens::TEXT_DISABLED);
	drawLine(std::format("Tracker replies {}", status.trackerReplies), tokens::SECONDARY_MUTED);
	drawLine(std::format("Tracker failures {}", status.trackerFailures), tokens::SECONDARY_MUTED);
	if (!status.dhtObservations.empty()) {
		drawLine("Recent DHT observations", tokens::SECONDARY);
	}
	for (const auto& observation : status.dhtObservations) {
		const auto age = std::chrono::duration_cast<std::chrono::seconds>(now - observation.observedAt).count();
		drawLine(std::format("{} {} nodes {}s", domain::DiagnosticPrivacy::AddressFamily(observation.endpoint), observation.nodes, age), tokens::SECONDARY_MUTED);
	}
	if (!status.networkEvents.empty()) {
		drawLine("Recent network events", tokens::SECONDARY);
		constexpr std::size_t VISIBLE_EVENTS = 6;
		const std::size_t first = status.networkEvents.size() > VISIBLE_EVENTS
			? status.networkEvents.size() - VISIBLE_EVENTS : 0;
		for (std::size_t eventIndex = first; eventIndex < status.networkEvents.size(); ++eventIndex) {
			const auto& event = status.networkEvents[eventIndex];
			drawLine(NetworkReportText::Describe(event, now), event.failure
				? tokens::WARNING_HEADING : tokens::SECONDARY_MUTED);
		}
	}
	return row + 6.0f;
}
}
