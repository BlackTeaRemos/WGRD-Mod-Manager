#include "manager/service/install/Service.h"

#include "manager/install/InstalledContentAuditor.h"
#include "manager/identity/ModNameOwnership.h"
#include "manager/text/ServiceText.h"

#include <system_error>
#include <utility>

namespace wgrd::manager {
std::expected<void, domain::InstallStartError> InstallService::Verify(const std::string_view identifier) {
	if (_busy) {
		return std::unexpected(domain::InstallStartError::Busy);
	}

	const auto installed = _installed->Find(identifier);
	if (!installed.has_value()) {
		return std::unexpected(domain::InstallStartError::UnknownIdentifier);
	}

	const auto decoded = DecodeStoredManifest_(installed->manifestDigest);
	if (!decoded.has_value()) {
		return std::unexpected(decoded.error());
	}
	if (installed->identifier != identifier || decoded->Identifier() != identifier
	    || decoded->ModName() != installed->modName || decoded->Version() != installed->version) {
		return std::unexpected(domain::InstallStartError::ManifestRejected);
	}
	if (ModNameOwnership::Conflicts(decoded->ModName(), identifier, *_receiver, _installed)) {
		return std::unexpected(domain::InstallStartError::NameConflict);
	}

	domain::SignedAnnounce repairAnnounce{};
	const auto retained = _receiver->Retained(std::string(identifier));
	if (retained.has_value() && retained->Identifier() == installed->identifier
	    && retained->version == installed->version
	    && retained->manifestDigest.ToHex() == installed->manifestDigest) {
		repairAnnounce = *retained;
	}

	bool expected = false;
	if (!_busy.compare_exchange_strong(expected, true)) {
		return std::unexpected(domain::InstallStartError::Busy);
	}

	JoinWorker_();
	_detailsOnly = false;

	{
		const std::scoped_lock lock(_guard);

		_announce = repairAnnounce;
		_target = *decoded;
		_plan = domain::InstallPlan();
		_awaitingManifest = false;
		_progress = domain::InstallProgress{};
		_progress.identifier = _target.Identifier();
		_progress.modName = _target.ModName();
		_progress.version = _target.Version();
		_progress.remoteBytes = _target.TotalBytes();
		_progress.verification = true;
	}

	Publish_(domain::InstallPhase::Verifying, std::string(text::VERIFY_CHECKING));

	_worker = std::thread([this]() {
			RunVerify_();
		}
	);

	return {};
}

void InstallService::RunVerify_() {
	domain::ModManifest target;

	{
		const std::scoped_lock lock(_guard);
		target = _target;
	}

	const std::filesystem::path modFolder = _modsDirectory / target.ModName();

	std::error_code failure;
	if (!std::filesystem::is_directory(modFolder, failure)) {
		Conclude_(domain::InstallPhase::Failed, std::string(text::VERIFY_FOLDER_MISSING));
		return;
	}

	const InstalledContentAuditor auditor(*_hasher);

	InstalledContentAuditor::Audit audit = auditor.Examine(
		target,
		modFolder,
		[this](const std::uint64_t verifiedBytes) {
			const std::scoped_lock lock(_guard);
			_progress.fetchedBytes = verifiedBytes;
		}
	);

	if (audit.damagedFiles.empty()) {
		Conclude_(domain::InstallPhase::Done, std::string(text::VERIFY_INTACT));
		return;
	}

	domain::SignedAnnounce announce;
	{
		const std::scoped_lock lock(_guard);
		announce = _announce;
	}
	if (announce.Identifier() != target.Identifier() || announce.version != target.Version()) {
		Conclude_(domain::InstallPhase::Failed, "Installed release repair unavailable");
		return;
	}

	Publish_(domain::InstallPhase::Planning, std::string(text::VERIFY_REPAIRING));

	StartFetch_(target, domain::InstallPlan(std::move(audit.damagedFiles), {}));
}


}
