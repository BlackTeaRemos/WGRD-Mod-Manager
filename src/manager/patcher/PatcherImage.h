#pragma once

#include <Windows.h>

#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <set>
#include <fstream>
#include <optional>
#include <string_view>
#include <vector>

namespace wgrd::manager {
class PatcherImage {
public:
    static bool SupportsNativeLoadBridge(const std::filesystem::path& path) {
        return SupportsExports_(path, {"WrgInProcessNdfRuntimeV1", "WrgNdfResolveDocumentV1",
            "WrgNdfReleaseBufferV1", "WrgNdfReadDocumentV1", "WrgNdfPlanAdmissionV1",
            "WrgNdfInstallNativeHooksV1", "WrgNdfSelectLoadDocumentV1"});
    }

private:
    static bool SupportsExports_(const std::filesystem::path& path,
        std::initializer_list<std::string_view> required) {
        const auto image = Read_(path);
        if (!image || image->_file.Machine != IMAGE_FILE_MACHINE_I386
            || !(image->_file.Characteristics & IMAGE_FILE_DLL)
            || image->_file.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER32)) {
            return false;
        }
        const auto optional = image->At_<IMAGE_OPTIONAL_HEADER32>(image->_optionalOffset);
        if (!optional || optional->Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC
            || optional->NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT) {
            return false;
        }
        const auto directory = optional->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        const auto exportOffset = image->Offset_(directory.VirtualAddress, sizeof(IMAGE_EXPORT_DIRECTORY));
        const auto exports = exportOffset ? image->At_<IMAGE_EXPORT_DIRECTORY>(*exportOffset) : std::nullopt;
        if (!exports || exports->NumberOfNames > 65536
            || exports->NumberOfFunctions == 0 || exports->NumberOfFunctions > 65536) {
            return false;
        }
        const auto names = image->Offset_(exports->AddressOfNames,
            static_cast<std::size_t>(exports->NumberOfNames) * sizeof(DWORD));
        const auto ordinals = image->Offset_(exports->AddressOfNameOrdinals,
            static_cast<std::size_t>(exports->NumberOfNames) * sizeof(WORD));
        const auto functions = image->Offset_(exports->AddressOfFunctions,
            static_cast<std::size_t>(exports->NumberOfFunctions) * sizeof(DWORD));
        if (!names || !ordinals || !functions) {
            return false;
        }
        std::set<std::string_view> pending(required);
        for (DWORD index = 0; index < exports->NumberOfNames && !pending.empty(); ++index) {
            const auto rva = image->At_<DWORD>(*names + static_cast<std::size_t>(index) * sizeof(DWORD));
            if (!rva) {
                return false;
            }
            for (auto capability = pending.begin(); capability != pending.end(); ++capability) {
                const auto offset = image->Offset_(*rva, capability->size() + 1);
                if (offset && std::memcmp(image->_bytes.data() + *offset, capability->data(), capability->size()) == 0
                    && image->_bytes[*offset + capability->size()] == 0) {
                    const auto ordinal = image->At_<WORD>(*ordinals + static_cast<std::size_t>(index) * sizeof(WORD));
                    if (!ordinal || *ordinal >= exports->NumberOfFunctions) {
                        return false;
                    }
                    const auto target = image->At_<DWORD>(*functions + static_cast<std::size_t>(*ordinal) * sizeof(DWORD));
                    if (!target || *target == 0 || !image->Offset_(*target, 1)
                        || (*target >= directory.VirtualAddress && *target - directory.VirtualAddress < directory.Size)) {
                        return false;
                    }
                    pending.erase(capability);
                    break;
                }
            }
        }
        return pending.empty();
    }

    template<class T>
    std::optional<T> At_(const std::size_t offset) const {
        if (offset > _bytes.size() || sizeof(T) > _bytes.size() - offset) {
            return std::nullopt;
        }
        T value{};
        std::memcpy(&value, _bytes.data() + offset, sizeof(value));
        return value;
    }

    std::optional<std::size_t> Offset_(const DWORD rva, const std::size_t size) const {
        for (std::size_t index = 0; index < _file.NumberOfSections; ++index) {
            const auto section = At_<IMAGE_SECTION_HEADER>(_optionalOffset + _file.SizeOfOptionalHeader
                + index * sizeof(IMAGE_SECTION_HEADER));
            if (!section || rva < section->VirtualAddress) {
                continue;
            }
            const std::size_t delta = static_cast<std::size_t>(rva - section->VirtualAddress);
            if (delta > section->SizeOfRawData || size > section->SizeOfRawData - delta) {
                continue;
            }
            const std::size_t offset = static_cast<std::size_t>(section->PointerToRawData) + delta;
            if (offset <= _bytes.size() && size <= _bytes.size() - offset) {
                return offset;
            }
        }
        return std::nullopt;
    }

    static std::optional<PatcherImage> Read_(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input) {
            return std::nullopt;
        }
        const auto size = input.tellg();
        if (size <= 0 || size > 64 * 1024 * 1024) {
            return std::nullopt;
        }
        PatcherImage image;
        image._bytes.resize(static_cast<std::size_t>(size));
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(image._bytes.data()), static_cast<std::streamsize>(size))) {
            return std::nullopt;
        }
        const auto dos = image.At_<IMAGE_DOS_HEADER>(0);
        if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0) {
            return std::nullopt;
        }
        const auto signature = image.At_<DWORD>(static_cast<std::size_t>(dos->e_lfanew));
        const auto file = image.At_<IMAGE_FILE_HEADER>(static_cast<std::size_t>(dos->e_lfanew) + sizeof(DWORD));
        if (!signature || *signature != IMAGE_NT_SIGNATURE || !file || !file->NumberOfSections
            || file->NumberOfSections > 96 || !(file->Characteristics & IMAGE_FILE_EXECUTABLE_IMAGE)) {
            return std::nullopt;
        }
        image._file = *file;
        image._optionalOffset = static_cast<std::size_t>(dos->e_lfanew) + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER);
        if (image._optionalOffset > image._bytes.size()
            || image._file.SizeOfOptionalHeader > image._bytes.size() - image._optionalOffset) {
            return std::nullopt;
        }
        return image;
    }

    std::vector<unsigned char> _bytes;
    IMAGE_FILE_HEADER _file{};
    std::size_t _optionalOffset = 0;
};
}
