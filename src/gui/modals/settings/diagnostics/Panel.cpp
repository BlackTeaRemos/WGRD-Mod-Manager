#include "gui/modals/settings/diagnostics/Panel.h"

#include "gui/modals/Section.h"
#include "gui/screens/transfers/network/ReportText.h"

#include <imgui.h>

#include <chrono>
#include <format>

namespace wgrd::gui {
void RuntimeDiagnosticsPanel::Draw(const ApplicationServices& services, std::string& notice) {
	ModalSection::Draw("Diagnostics");
	if (services.diagnostics == nullptr) {
		ImGui::TextUnformatted("Run logging unavailable");
		return;
	}
	const domain::LogSnapshot log = services.diagnostics->Snapshot();
	ImGui::TextUnformatted(log.path.empty() ? "No writable log" : "Local diagnostic logs");
	ImGui::TextUnformatted("Identifying details redacted");
	const std::string capacity = std::format("{} of {} bytes", log.bytesWritten, log.maximumBytes);
	ImGui::TextUnformatted(capacity.c_str());
	ImGui::TextUnformatted("Eight rotating log files");
	if (log.capacityReached) {
		ImGui::TextUnformatted("Run log limit reached");
	}
	if (!log.failure.empty()) {
		ImGui::TextUnformatted("Log storage unavailable");
	}
	if (ImGui::Button("Copy diagnostics")) {
		std::string report = services.swarm != nullptr
			? NetworkReportText::Build(services.swarm->Status(), std::chrono::steady_clock::now())
			: "Network unavailable\n";
		report += std::format("Run token {}\nLog bytes {}\nLog limit {}\nCapacity reached {}\nLog unavailable {}\n",
			log.runToken, log.bytesWritten, log.maximumBytes, log.capacityReached, !log.failure.empty());
		report += "Recent run events\n";
		for (const std::string& line : log.recentLines) {
			report += line;
		}
		ImGui::SetClipboardText(report.c_str());
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(log.path.empty() || services.paths == nullptr);
	if (ImGui::Button("Open logs")) {
		notice = services.paths->OpenFolder(log.path.parent_path()).has_value() ? "" : "Logs could not open";
	}
	ImGui::EndDisabled();
}
}
