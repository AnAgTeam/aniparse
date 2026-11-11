/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/source/overrides/SourceOverrides.hpp"

#include <boost/json.hpp>
#include <cmath>
#include <limits>

namespace aniparse {

expected<SourceOverrides, OverridesError> decode_overrides(
    std::string_view payload, std::string_view signature,
    const SignatureVerifier& verifier, uint64_t min_revision) {
	// Verify the raw bytes first; never parse an unverified payload.
	if (!verifier.verify(payload, signature)) {
		return unexpected(OverridesError::BadSignature);
	}

	// Boost.JSON throws on malformed input; fold that into the error channel.
	boost::json::value parsed;
	try {
		parsed = boost::json::parse(payload);
	} catch (const std::exception&) {
		return unexpected(OverridesError::BadFormat);
	}

	const boost::json::object* root = parsed.if_object();
	if (!root) {
		return unexpected(OverridesError::BadFormat);
	}

	const boost::json::value* version = root->if_contains("schema_version");
	if (!version || !version->is_number()) {
		return unexpected(OverridesError::BadFormat);
	}
	// Preserve the signed payload's existing numeric coercion: floating-point
	// counters are truncated, and integer revisions retain all 64 bits.
	if (std::trunc(version->to_number<double>()) != overrides_schema_version) {
		return unexpected(OverridesError::UnsupportedVersion);
	}

	const boost::json::value* revision = root->if_contains("revision");
	if (!revision || !revision->is_number()) {
		return unexpected(OverridesError::BadFormat);
	}

	SourceOverrides data;
	if (revision->is_int64()) {
		data.revision = static_cast<uint64_t>(revision->as_int64());
	} else if (revision->is_uint64()) {
		data.revision = revision->as_uint64();
	} else {
		const double number = revision->as_double();
		constexpr double signed_min = std::numeric_limits<std::int64_t>::min();
		constexpr double signed_limit = -signed_min;
		if (number < signed_min || number >= signed_limit) {
			return unexpected(OverridesError::BadFormat);
		}
		data.revision = static_cast<uint64_t>(static_cast<std::int64_t>(number));
	}
	if (data.revision <= min_revision) {
		return unexpected(OverridesError::StaleRevision);
	}

	// Read a string array under an entry (domains / mirrors), dropping
	// any non-string element.
	auto read_urls = [](const boost::json::object& fields, const char* key) {
		std::vector<std::string> out;
		if (const auto* value = fields.if_contains(key); value && value->is_array()) {
			for (const boost::json::value& item : value->as_array()) {
				if (const boost::json::string* url = item.if_string()) {
					out.emplace_back(url->c_str(), url->size());
				}
			}
		}
		return out;
	};

	// Read owner domains and patterns, plus optional extractor mirrors, into the
	// given maps; entries without a fields object, and empty lists, are skipped. Both
	// the "parsers" and the "extractors" sections share the domains/mirrors/patterns
	// shape; parser origins are read separately from profiles. "patterns" is a nested
	// short-key -> pattern-text object fed into a RegexSource.
	auto read_section = [&read_urls](
	                        const boost::json::object& section, auto& domains,
	                        std::map<std::string, std::vector<std::string>, std::less<>>* mirrors,
	                        auto& patterns) {
		for (const boost::json::key_value_pair& entry : section) {
			const boost::json::object* fields = entry.value().if_object();
			if (!fields) {
				continue;
			}
			std::string id(entry.key());
			std::vector<std::string> entry_domains = read_urls(*fields, "domains");
			if (!entry_domains.empty()) {
				domains.emplace(id, std::move(entry_domains));
			}
			if (mirrors) {
				std::vector<std::string> entry_mirrors = read_urls(*fields, "mirrors");
				if (!entry_mirrors.empty()) {
					mirrors->emplace(id, std::move(entry_mirrors));
				}
			}
			if (const auto* value = fields->if_contains("patterns"); value && value->is_object()) {
				std::map<std::string, std::string, std::less<>> owner_patterns;
				for (const boost::json::key_value_pair& pattern : value->as_object()) {
					if (const boost::json::string* text = pattern.value().if_string()) {
						owner_patterns.emplace(std::string(pattern.key()),
						                       std::string(text->c_str(), text->size()));
					}
				}
				if (!owner_patterns.empty()) {
					patterns.emplace(std::move(id), std::move(owner_patterns));
				}
			}
		}
	};

	if (const auto* value = root->if_contains("parsers"); value && value->is_object()) {
		const auto& parsers = value->as_object();
		read_section(parsers, data.domains, nullptr, data.patterns);
		// Parser request origins are declared exclusively inside profiles.
		for (const auto& owner : parsers) {
			const auto* fields = owner.value().if_object();
			if (!fields) {
				continue;
			}
			const auto* profiles_value = fields->if_contains("profiles");
			if (!profiles_value) {
				continue;
			}
			const auto* profiles = profiles_value->if_object();
			if (!profiles) {
				return unexpected(OverridesError::BadFormat);
			}
			for (const auto& entry : *profiles) {
				const auto* profile = entry.value().if_object();
				if (entry.key().empty() || !profile) {
					return unexpected(OverridesError::BadFormat);
				}
				const auto key = std::make_pair(std::string(owner.key()), std::string(entry.key()));
				if (const auto* mirrors = profile->if_contains("mirrors")) {
					if (!mirrors->is_array()) {
						return unexpected(OverridesError::BadFormat);
					}
					for (const auto& url : mirrors->as_array()) {
						if (!url.is_string() || url.as_string().empty()) {
							return unexpected(OverridesError::BadFormat);
						}
					}
					data.profiles[key].mirrors = read_urls(*profile, "mirrors");
				}
				if (const auto* origin = profile->if_contains("canonical_base_url")) {
					if (!origin->is_string() || origin->as_string().empty()) {
						return unexpected(OverridesError::BadFormat);
					}
					data.profiles[key].canonical_base_url = std::string(origin->as_string());
				}
			}
		}

	}

	if (const auto* value = root->if_contains("extractors"); value && value->is_object()) {
		read_section(value->as_object(), data.extractor_domains, &data.extractor_mirrors,
		             data.extractor_patterns);
	}

	// Selectors are a flat name -> CSS table, fed straight into a SelectorSource.
	if (const auto* value = root->if_contains("selectors"); value && value->is_object()) {
		for (const boost::json::key_value_pair& entry : value->as_object()) {
			if (const boost::json::string* css = entry.value().if_string()) {
				data.selectors.emplace(std::string(entry.key()),
				                       std::string(css->c_str(), css->size()));
			}
		}
	}

	return data;
}

} // namespace aniparse
