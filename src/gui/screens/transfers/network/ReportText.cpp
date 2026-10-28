#include "gui/screens/transfers/network/ReportText.h"

#include "domain/BuildInfo.h"
#include "domain/diagnostics/Privacy.h"

#include <algorithm>
#include <format>

namespace wgrd::gui {
std::string NetworkReportText::Describe(const domain::NetworkDiagnosticEvent& event,
	const std::chrono::steady_clock::time_point now) {
	const auto age = std::max<std::int64_t>(0,
		std::chrono::duration_cast<std::chrono::seconds>(now - event.observedAt).count());
	const std::size_t separator = event.message.find(' ');
	const std::string category = domain::DiagnosticPrivacy::Category(event.message.substr(0, separator));
	return std::format("{}s ago {} {}", age, category,
		domain::DiagnosticPrivacy::Message(category, event.message));
}

std::string NetworkReportText::Build(const domain::SwarmStatus& status,
	const std::chrono::steady_clock::time_point now) {
	std::string report = std::format("WGRD Mod Manager {}\nBuild {}\n",
		domain::DiagnosticPrivacy::Message("application_version", domain::build::VERSION),
		domain::DiagnosticPrivacy::Message("application_commit", domain::build::COMMIT));
	report += std::format("Transport {}\nAddresses redacted\n",
		domain::DiagnosticPrivacy::Message("transport_version", status.transportVersion));
	report += "Listener ports redacted\n";
	report += status.dhtRunning ? "DHT engine running\n" : "DHT engine inactive\n";
	report += status.dhtStatisticsAvailable
		? std::format("DHT routing entries {}\n", status.dhtNodes)
		: "DHT statistics unavailable\n";
	if (status.dhtStatisticsAvailable) {
		const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(now - status.statisticsObservedAt).count();
		report += std::format("Statistics age {}ms\n", age);
	}
	report += "Transport properties\n";
	for (const auto& [property, value] : status.transportProperties) {
		report += domain::DiagnosticPrivacy::Category(property) + " "
			+ domain::DiagnosticPrivacy::Message(property, value) + "\n";
	}
	report += "Session metrics\n";
	for (const auto& [metric, value] : status.metrics) {
		report += std::format("{} {}\n", metric, value);
	}
	report += "Last bind observations\n";
	report += status.ipv4BindEvent ? "IPv4 " + Describe(*status.ipv4BindEvent, now) + "\n" : "IPv4 bind unreported\n";
	report += status.ipv6BindEvent ? "IPv6 " + Describe(*status.ipv6BindEvent, now) + "\n" : "IPv6 bind unreported\n";
	if (status.lastListenFailure) {
		report += "Last bind failure\n" + Describe(*status.lastListenFailure, now) + "\n";
	}
	report += "Events describe past observations\n";
	report += "Current reachability unverified\n";
	report += std::format("Tracker replies {}\nTracker peers {}\nTracker failures {}\n",
		status.trackerReplies, status.trackerPeers, status.trackerFailures);
	report += "Recent DHT observations\n";
	for (const auto& observation : status.dhtObservations) {
		const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(now - observation.observedAt).count();
		report += std::format("Family {}\nRouting entries {}\nSample age {}ms\n",
			domain::DiagnosticPrivacy::AddressFamily(observation.endpoint), observation.nodes, age);
	}
	report += std::format("Earlier events omitted {}\n", status.omittedNetworkEvents);
	report += "Recent network events\n";
	for (const auto& event : status.networkEvents) {
		report += Describe(event, now) + "\n";
	}
	return report;
}
}
