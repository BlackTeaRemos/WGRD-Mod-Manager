#include "manager/scan/ModMetadataReader.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <string>
#include <system_error>

namespace wgrd::manager {
std::string ModMetadataReader::Field_(const void* document, const std::string_view key) {
	const auto& parsed = *static_cast<const nlohmann::json*>(document);

	const std::string name(key);
	if (!parsed.contains(name) || !parsed.at(name).is_string()) {
		return {};
	}

	std::string value = parsed.at(name).get<std::string>();
	if (value.size() > FIELD_LIMIT) {
		std::size_t boundary = FIELD_LIMIT;
		while (boundary > 0 && (static_cast<unsigned char>(value[boundary]) & 0xC0) == 0x80) {
			--boundary;
		}
		value.resize(boundary);
	}

	return value;
}

bool ModMetadataReader::LayerSupported_(const void* document, const std::filesystem::path& modDirectory) {
    const auto& parsed = *static_cast<const nlohmann::json*>(document);
    const auto packs = parsed.find("packs");
    if (Field_(document, "ndf") != "overlay.ndaf" || packs == parsed.end() || !packs->is_array()) {
        return false;
    }
    const std::string identity = Field_(document, "layer_id");
    if (identity.empty() || identity.size() > 128
        || !std::ranges::all_of(identity, [](const char value) {
            return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z')
                || (value >= '0' && value <= '9') || value == '-' || value == '_' || value == '.';
        })) {
        return false;
    }
    if (!std::ranges::all_of(*packs, [](const auto& pack) {
        return pack.is_string() && !pack.template get_ref<const std::string&>().empty();
    })) {
        return false;
    }

    const auto baseline = parsed.find("baseline");
    const bool hasBaseline = baseline != parsed.end() && !baseline->is_null();
    if (hasBaseline && (!baseline->is_object() || baseline->size() != 4
        || !baseline->contains("contractVersion") || !baseline->at("contractVersion").is_number_integer()
        || baseline->at("contractVersion") != 1 || Field_(&*baseline, "gameRevision").empty()
        || !baseline->contains("parents") || !baseline->at("parents").is_array()
        || baseline->at("parents").size() > 256
        || !baseline->contains("documents") || !baseline->at("documents").is_array())) {
        return false;
    }

    const auto resources = parsed.find("resources");
    if (resources != parsed.end() && !resources->is_null()) {
        if (!hasBaseline || !resources->is_object() || resources->size() != 2
            || !resources->contains("format") || !resources->at("format").is_number_integer()
            || resources->at("format") != 2
            || !resources->contains("entries") || !resources->at("entries").is_array()) {
            return false;
        }
    }
    const auto overlay = modDirectory / "overlay.ndaf";
    std::error_code failure;
    const auto status = std::filesystem::symlink_status(overlay, failure);
    if (failure || !std::filesystem::is_regular_file(status)) {
        return false;
    }
    const auto bytes = std::filesystem::file_size(overlay, failure);
    return !failure && bytes > 0 && bytes <= UINT32_MAX;
}

bool ModMetadataReader::HasAppendTier_(const std::filesystem::path& modDirectory) {
    std::error_code failure;
    std::filesystem::directory_iterator entries(modDirectory, failure);
    const std::filesystem::directory_iterator end;
    for (; entries != end; entries.increment(failure)) {
        if (failure) {
            return false;
        }
        const std::string name = entries->path().filename().string();
        if (name.empty() || name.front() == '.') {
            continue;
        }
        if (!entries->is_directory(failure)) {
            if (failure) {
                return false;
            }
            continue;
        }
        const std::filesystem::path candidate = entries->path() / "NDF_Win.dat";
        const bool exists = std::filesystem::exists(candidate, failure);
        if (failure) {
            return false;
        }
        if (exists && std::filesystem::is_regular_file(candidate, failure)) {
            return true;
        }
        if (failure) {
            return false;
        }
    }
    return false;
}

domain::ModMetadata ModMetadataReader::Read(const std::filesystem::path& modDirectory) {
	domain::ModMetadata metadata;

    std::filesystem::path manifest = modDirectory / std::string(FILE_NAME);
    bool legacy = false;

	std::error_code failure;
    if (!std::filesystem::exists(manifest, failure)) {
        if (failure) {
            return metadata;
        }
        manifest = modDirectory / std::string(LEGACY_FILE_NAME);
        legacy = true;
    }
	if (!std::filesystem::is_regular_file(manifest, failure) || failure) {
		return metadata;
	}

	if (std::filesystem::file_size(manifest, failure) > MAXIMUM_BYTES || failure) {
		return metadata;
	}

	std::ifstream input(manifest, std::ios::binary);
	if (!input) {
		return metadata;
	}

	const nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
	if (parsed.is_discarded() || !parsed.is_object()) {
		return metadata;
	}

	metadata.present = true;
	metadata.name = Field_(&parsed, "name");
	metadata.version = Field_(&parsed, "version");
	metadata.author = Field_(&parsed, "author");
	metadata.description = Field_(&parsed, "description");
	metadata.builtFromRevision = Field_(&parsed, "built_from_revision");
	metadata.sourceRevision = domain::GameBuild::Parse(metadata.builtFromRevision);
	const auto pin = parsed.find("pin_revision");
	if (pin != parsed.end() && !pin->is_null()) {
		const auto pinned = pin->is_string()
			? domain::GameBuild::Parse(pin->get_ref<const std::string&>())
			: pin->is_number_integer() ? domain::GameBuild::Parse(pin->dump()) : std::nullopt;
		if (!pinned) {
			metadata.sourceRevision.reset();
		} else if (pinned->Value() != 0) {
			metadata.sourceRevision = pinned;
		}
	}
	if (metadata.sourceRevision && metadata.sourceRevision->Value() == 0) {
		metadata.sourceRevision.reset();
	}
	metadata.createdWith = Field_(&parsed, "created_with");
	metadata.tier = Field_(&parsed, "tier");
	const std::string delivery = Field_(&parsed, "delivery");
    metadata.appendsTier = delivery == "append" && HasAppendTier_(modDirectory);
	if (delivery == "layered") {
		const bool tierValid = !metadata.tier.empty() && metadata.tier.size() <= 31
			&& std::ranges::all_of(metadata.tier, [](const char value) {
				return value >= '0' && value <= '9';
			});
        bool tierDirectory = false;
        if (tierValid) {
            const std::filesystem::path path = modDirectory / metadata.tier;
            const bool exists = std::filesystem::exists(path, failure);
            tierDirectory = !failure && (!exists || std::filesystem::is_directory(path, failure));
        }
        metadata.delivery = !legacy && tierDirectory && LayerSupported_(&parsed, modDirectory)
            ? domain::ModDelivery::Layered : domain::ModDelivery::Unsupported;
	} else if ((!delivery.empty() && delivery != "append" && delivery != "replace")
		|| (parsed.contains("delivery") && !parsed.at("delivery").is_string())) {
		metadata.delivery = domain::ModDelivery::Unsupported;
	}

	if (parsed.contains("packs") && parsed.at("packs").is_array()) {
		metadata.packCount = parsed.at("packs").size();
	}

	return metadata;
}
}
