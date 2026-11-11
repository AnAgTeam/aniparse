/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "catch_amalgamated.hpp"

#include <aniparse/source/overrides/SourceOverrides.hpp>

#include <string>
#include <string_view>
#include <limits>
#include <vector>

using namespace aniparse;

namespace {
// Records what it was asked to verify and answers a fixed yes/no, so tests drive
// the crypto seam without a real key.
struct StubVerifier : SignatureVerifier {
	bool answer;
	explicit StubVerifier(bool answer) : answer(answer) {}
	bool verify(std::string_view, std::string_view) const override { return answer; }
};

constexpr std::string_view good_payload = R"({
    "schema_version": 1,
    "revision": 7,
    "parsers": {
        "ExampleParser": { "domains": ["example.com", "example.org"] },
        "OtherParser":   { "domains": ["other.example"] }
    }
})";
} // namespace

TEST_CASE("decode_overrides accepts a signed, well-formed payload") {
	StubVerifier verifier(true);
	auto result = decode_overrides(good_payload, "sig", verifier);
	REQUIRE(result.has_value());
	CHECK(result->revision == 7);
	REQUIRE(result->domains.contains("ExampleParser"));
	CHECK(result->domains.at("ExampleParser") == std::vector<std::string>{ "example.com", "example.org" });
	CHECK(result->domains.at("OtherParser") == std::vector<std::string>{ "other.example" });
}

TEST_CASE("decode_overrides rejects a bad signature before parsing") {
	StubVerifier verifier(false);
	auto result = decode_overrides(good_payload, "sig", verifier);
	REQUIRE_FALSE(result.has_value());
	CHECK(result.error() == OverridesError::BadSignature);
}

TEST_CASE("decode_overrides rejects malformed JSON") {
	StubVerifier verifier(true);
	auto result = decode_overrides("{ not json", "sig", verifier);
	REQUIRE_FALSE(result.has_value());
	CHECK(result.error() == OverridesError::BadFormat);
}

TEST_CASE("decode_overrides rejects an unsupported schema version") {
	StubVerifier verifier(true);
	std::string_view payload = R"({ "schema_version": 2, "revision": 7, "parsers": {} })";
	auto result = decode_overrides(payload, "sig", verifier);
	REQUIRE_FALSE(result.has_value());
	CHECK(result.error() == OverridesError::UnsupportedVersion);
}

TEST_CASE("decode_overrides rejects a non-newer revision (anti-rollback)") {
	StubVerifier verifier(true);
	// min_revision == payload revision -> not strictly newer.
	auto result = decode_overrides(good_payload, "sig", verifier, 7);
	REQUIRE_FALSE(result.has_value());
	CHECK(result.error() == OverridesError::StaleRevision);
}

TEST_CASE("decode_overrides accepts a strictly newer revision") {
	StubVerifier verifier(true);
	auto result = decode_overrides(good_payload, "sig", verifier, 6);
	REQUIRE(result.has_value());
	CHECK(result->revision == 7);
}

TEST_CASE("decode_overrides reads the flat top-level selectors table") {
	StubVerifier verifier(true);
	std::string_view payload = R"({
        "schema_version": 1,
        "revision": 2,
        "parsers": {},
        "selectors": { "example.info.description": "#desc", "example.card.link": "a.card" }
    })";
	auto result = decode_overrides(payload, "sig", verifier);
	REQUIRE(result.has_value());
	REQUIRE(result->selectors.contains("example.info.description"));
	CHECK(result->selectors.at("example.info.description") == "#desc");
	CHECK(result->selectors.at("example.card.link") == "a.card");
}

TEST_CASE("decode_overrides reads per-parser mirror base URLs alongside domains") {
	StubVerifier verifier(true);
	std::string_view payload = R"({
        "schema_version": 1,
        "revision": 3,
        "parsers": {
            "ExampleParser": {
                "domains": ["example.com"],
                "profiles": {"main": {"mirrors": ["https://m0.example.com", "https://m1.example.com"]}}
            }
        }
    })";
	auto result = decode_overrides(payload, "sig", verifier);
	REQUIRE(result.has_value());
	REQUIRE(result->profiles.contains({"ExampleParser", "main"}));
	CHECK((*result->profiles.at({"ExampleParser", "main"}).mirrors) ==
	      std::vector<std::string>{ "https://m0.example.com", "https://m1.example.com" });
	// domains and mirrors are independent fields on the same parser entry.
	CHECK(result->domains.at("ExampleParser") == std::vector<std::string>{ "example.com" });
}

TEST_CASE("decode_overrides reads a parser canonical frontend origin") {
	StubVerifier verifier(true);
	std::string_view payload = R"({
        "schema_version": 1,
        "revision": 3,
        "parsers": {
            "ExampleParser": {
                "profiles": {"main": {"canonical_base_url": "https://frontend.example.com"}}
            }
        }
    })";
	auto result = decode_overrides(payload, "sig", verifier);
	REQUIRE(result.has_value());
	REQUIRE(result->profiles.contains({"ExampleParser", "main"}));
	CHECK((*result->profiles.at({"ExampleParser", "main"}).canonical_base_url) == "https://frontend.example.com");
}

TEST_CASE("decode_overrides reads the extractors section into separate maps") {
	StubVerifier verifier(true);
	std::string_view payload = R"({
        "schema_version": 1,
        "revision": 4,
        "parsers": {
            "SharedId": { "domains": ["parser.example"], "profiles": {"main": {"mirrors": ["https://parser-live.example"]}} }
        },
        "extractors": {
            "SharedId": { "domains": ["extractor.example"], "mirrors": ["https://extractor-live.example"] }
        }
    })";
	auto result = decode_overrides(payload, "sig", verifier);
	REQUIRE(result.has_value());
	// Parser and extractor entries land in separate maps even under the same id.
	CHECK(result->domains.at("SharedId") == std::vector<std::string>{ "parser.example" });
	CHECK((*result->profiles.at({"SharedId", "main"}).mirrors) == std::vector<std::string>{ "https://parser-live.example" });
	CHECK(result->extractor_domains.at("SharedId") == std::vector<std::string>{ "extractor.example" });
	CHECK(result->extractor_mirrors.at("SharedId") ==
	      std::vector<std::string>{ "https://extractor-live.example" });
}

TEST_CASE("decode_overrides reads per-entry regex pattern overrides") {
	StubVerifier verifier(true);
	std::string_view payload = R"json({
        "schema_version": 1,
        "revision": 5,
        "parsers": {
            "ExampleParser": { "patterns": { "info.id": "/x/(?<id>\\d+)" } }
        },
        "extractors": {
            "SomeExtractor": { "patterns": { "video_path": "/v/[^\"']+?\\.mp4" } }
        }
    })json";
	auto result = decode_overrides(payload, "sig", verifier);
	REQUIRE(result.has_value());
	REQUIRE(result->patterns.contains("ExampleParser"));
	CHECK(result->patterns.at("ExampleParser").at("info.id") == R"(/x/(?<id>\d+))");
	REQUIRE(result->extractor_patterns.contains("SomeExtractor"));
	CHECK(result->extractor_patterns.at("SomeExtractor").at("video_path") == R"(/v/[^"']+?\.mp4)");
}

TEST_CASE("decode_overrides treats a missing required field as bad format") {
	StubVerifier verifier(true);
	std::string_view no_revision = R"({ "schema_version": 1, "parsers": {} })";
	auto result = decode_overrides(no_revision, "sig", verifier);
	REQUIRE_FALSE(result.has_value());
	CHECK(result.error() == OverridesError::BadFormat);
}

TEST_CASE("decode_overrides preserves numeric counter representations") {
	StubVerifier verifier(true);
	SECTION("floating counters retain truncation") {
		auto result = decode_overrides(R"({"schema_version":1.75,"revision":7.875})", "sig", verifier);
		REQUIRE(result);
		CHECK(result->revision == 7);
	}
	SECTION("integer revisions do not pass through floating point") {
		auto result = decode_overrides(R"({"schema_version":1,"revision":9007199254740993})", "sig", verifier);
		REQUIRE(result);
		CHECK(result->revision == 9007199254740993ULL);
	}
	SECTION("the full unsigned revision range is preserved") {
		auto result = decode_overrides(R"({"schema_version":1,"revision":18446744073709551615})", "sig", verifier);
		REQUIRE(result);
		CHECK(result->revision == std::numeric_limits<std::uint64_t>::max());
	}
	SECTION("out-of-range floating revisions fail before an integer cast") {
		for (auto revision : {"1e30", "-1e30", "9223372036854775808.0"}) {
			INFO(revision);
			auto result = decode_overrides(std::string(R"({"schema_version":1,"revision":)") + revision + "}", "sig", verifier);
			REQUIRE_FALSE(result);
			CHECK(result.error() == OverridesError::BadFormat);
		}
	}
}

TEST_CASE("decode_overrides keeps validation order") {
	StubVerifier rejected(false);
	auto unverified = decode_overrides("not JSON", "sig", rejected);
	REQUIRE_FALSE(unverified);
	CHECK(unverified.error() == OverridesError::BadSignature);

	StubVerifier verified(true);
	const std::pair<std::string_view, OverridesError> cases[] = {
	    {R"({"schema_version":null})", OverridesError::BadFormat},
	    {R"({"schema_version":2})", OverridesError::UnsupportedVersion},
	    {R"({"schema_version":1,"revision":"8"})", OverridesError::BadFormat},
	    {R"({"schema_version":1,"revision":7,"parsers":{"Example":{"profiles":null}}})", OverridesError::StaleRevision},
	};
	for (auto [payload, error] : cases) {
		INFO(payload);
		auto result = decode_overrides(payload, "sig", verified, 7);
		REQUIRE_FALSE(result);
		CHECK(result.error() == error);
	}
}

TEST_CASE("decode_overrides filters optional settings independently of the JSON build policy") {
	StubVerifier verifier(true);
	auto result = decode_overrides(R"({
        "schema_version":1, "revision":1,
        "parsers":{
            "Ignored":null,
            "Empty":{"domains":42,"patterns":[]},
            "Example":{"domains":["example.com",null,42,""],
                       "patterns":{"title":"h1","skip":false,"empty":""}}
        },
        "extractors":{
            "Ignored":[],
            "Example":{"domains":[false,"cdn.example"],
                       "mirrors":[null,"https://cdn.example"],
                       "patterns":{"path":"video","skip":null}}
        },
        "selectors":{"title":"h1","skip":{},"empty":""}
    })", "sig", verifier);
	REQUIRE(result);
	CHECK(result->domains.size() == 1);
	CHECK(result->domains.at("Example") == std::vector<std::string>{"example.com", ""});
	CHECK(result->patterns.size() == 1);
	CHECK(result->patterns.at("Example").size() == 2);
	CHECK(result->patterns.at("Example").at("title") == "h1");
	CHECK(result->patterns.at("Example").at("empty").empty());
	CHECK(result->extractor_domains.size() == 1);
	CHECK(result->extractor_domains.at("Example") == std::vector<std::string>{"cdn.example"});
	CHECK(result->extractor_mirrors.at("Example") == std::vector<std::string>{"https://cdn.example"});
	CHECK(result->extractor_patterns.at("Example").size() == 1);
	CHECK(result->extractor_patterns.at("Example").at("path") == "video");
	CHECK(result->selectors.size() == 2);
	CHECK(result->selectors.at("title") == "h1");
	CHECK(result->selectors.at("empty").empty());

	for (auto section : {"null", "[]", "42", R"("invalid")"}) {
		INFO(section);
		const auto payload = std::string(R"({"schema_version":1,"revision":1,"parsers":)") + section
		    + R"(,"extractors":)" + section + R"(,"selectors":)" + section + "}";
		auto ignored = decode_overrides(payload, "sig", verifier);
		REQUIRE(ignored);
		CHECK(ignored->domains.empty());
		CHECK(ignored->profiles.empty());
		CHECK(ignored->extractor_domains.empty());
		CHECK(ignored->selectors.empty());
	}
}
