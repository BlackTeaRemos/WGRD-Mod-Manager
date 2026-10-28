#include "gui/application/diagnostics/Observer.h"

#include <format>

namespace wgrd::gui {
void RuntimeDiagnostics::Observe(const ApplicationServices& services, const Win32Window& window) {
	if (services.diagnostics == nullptr) {
		return;
	}
	const bool seeding = services.seeding != nullptr && services.seeding->Enabled();
	const std::size_t seeds = services.seeding != nullptr ? services.seeding->Entries().size() : 0;
	const domain::InstallProgress install = services.install != nullptr
		? services.install->Progress() : domain::InstallProgress{};
	const std::string state = std::format("visible={} tray_registered={} seeding_enabled={} seed_entries={} install_phase={}",
		window.Visible(), window.TrayVisible(), seeding, seeds, static_cast<int>(install.phase));
	if (state != _lastState) {
		services.diagnostics->Write("runtime_state", state + " install_message=" + install.message);
		_lastState = state;
	}
	const auto now = std::chrono::steady_clock::now();
	if (now - _lastSnapshot < std::chrono::seconds(30)) {
		return;
	}
	_lastSnapshot = now;
	services.diagnostics->Write("window_snapshot", std::format("visible={} tray_registered={} width={} height={} dpi_scale={}",
		window.Visible(), window.TrayVisible(), window.Width(), window.Height(), window.Scale()));
	if (services.seeding != nullptr) {
		services.diagnostics->Write("seeding_snapshot", std::format("enabled={} entries={} uploaded_bytes={}",
			seeding, seeds, services.seeding->UploadedBytes()));
	}
	services.diagnostics->Write("install_snapshot", std::format("phase={} peers={} fetched_bytes={} remote_bytes={} pending_writes={} message={}",
		static_cast<int>(install.phase), install.peers, install.fetchedBytes, install.remoteBytes, install.pendingWrites, install.message));
	if (services.gossip != nullptr) {
		const auto& gossip = services.gossip->Gossip();
		services.diagnostics->Write("gossip_snapshot", std::format("running={} control_valid={} peers={} control_peers={} offers_in={} records_in={} rejected={} peer_error={}",
			gossip.running, gossip.controlValid, gossip.peers, gossip.controlPeers, gossip.offersReceived,
			gossip.recordsReceived, gossip.recordsRejected, gossip.lastPeerError));
	}
}
}
