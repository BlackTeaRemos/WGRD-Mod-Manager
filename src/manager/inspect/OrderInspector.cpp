#include "manager/inspect/OrderInspector.h"

#include <algorithm>

namespace wgrd::manager {
std::vector<domain::Annotation> OrderInspector::Inspect(
	const domain::LoadOrder& order,
	const std::span<const domain::InstalledMod> installed
) const {
	std::vector<domain::Annotation> annotations;
	const auto enabledCount = std::ranges::count_if(order.Entries(), [](const domain::OrderEntry& entry) {
		return entry.enabled;
	});

	for (const domain::OrderEntry& entry : order.Entries()) {
		if (!entry.enabled) {
			continue;
		}

		const domain::InstalledMod* mod = FindInstalled_(installed, entry.folder);
		if (mod == nullptr) {
			annotations.push_back(domain::Annotation{
					entry.folder, domain::AnnotationCategory::FolderAbsent, domain::AnnotationSeverity::Blocking, "missing", "folder not present"
				}
			);
			continue;
		}
		if (mod->metadata.delivery == domain::ModDelivery::Unsupported) {
			annotations.push_back({entry.folder, domain::AnnotationCategory::DeliveryUnsupported,
				domain::AnnotationSeverity::Blocking, "format", "unsupported mod format"});
		} else if (enabledCount > 1 && mod->metadata.delivery == domain::ModDelivery::Current) {
			annotations.push_back({entry.folder, domain::AnnotationCategory::DeliveryIsolation,
				domain::AnnotationSeverity::Blocking, "format", "current format requires isolation"});
		} else if (enabledCount > 32 && mod->metadata.delivery == domain::ModDelivery::Layered) {
			annotations.push_back({entry.folder, domain::AnnotationCategory::LayerLimit,
				domain::AnnotationSeverity::Blocking, "format", "layered mod limit exceeded"});
		}
	}

	return annotations;
}

const domain::InstalledMod* OrderInspector::FindInstalled_(
	const std::span<const domain::InstalledMod> installed,
	const domain::InstallFolder& folder
) noexcept {
	for (const domain::InstalledMod& candidate : installed) {
		if (candidate.folder == folder) {
			return &candidate;
		}
	}

	return nullptr;
}
}
