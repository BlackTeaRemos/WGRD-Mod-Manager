#pragma once

#include <string>
#include <string_view>

namespace wgrd::domain {
class DiagnosticPrivacy {
public:
	[[nodiscard]] static std::string Category(std::string_view category);
	[[nodiscard]] static std::string Message(std::string_view category, std::string_view message);
	[[nodiscard]] static std::string AddressFamily(std::string_view endpoint);
};
}
