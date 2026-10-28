#include "domain/diagnostics/Privacy.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("diagnostics omit identifying details") {
	using wgrd::domain::DiagnosticPrivacy;
	const auto sanitized = DiagnosticPrivacy::Message("torrent_snapshot",
		R"(hash=abcdef0123456789 name=PrivateMod path=C:/Users/Alice/Mods tracker=https://user:password@example.test/token peers=3 code=5)");
	REQUIRE(sanitized == "peers=3 code=5");
	REQUIRE(DiagnosticPrivacy::Message("listen_interfaces", "[2001:db8::1]:6881") == "Details withheld");
	REQUIRE(DiagnosticPrivacy::Message("bootstrap_nodes", "private.example.test:25401") == "Details withheld");
	REQUIRE(DiagnosticPrivacy::Message("unexpected", "private data") == "Details withheld");
	REQUIRE(DiagnosticPrivacy::Category("private identifier") == "other");
	REQUIRE(DiagnosticPrivacy::Message("transport_snapshot", "dht.dht_messages_in=42") == "dht.dht_messages_in=42");
	REQUIRE(DiagnosticPrivacy::Message("peer_error_alert", "code=5 category=system") == "code=5 category=system");
	REQUIRE(DiagnosticPrivacy::AddressFamily("[2001:db8::1]:6881") == "IPv6");
	REQUIRE(DiagnosticPrivacy::AddressFamily("[192.0.2.1]:6881") == "IPv4");
}
