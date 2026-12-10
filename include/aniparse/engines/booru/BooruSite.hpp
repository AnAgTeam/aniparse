/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/source/ParserDeclaration.hpp"

#include <optional>
#include <string_view>

namespace aniparse::engines {

struct BooruEngine;

/**
 * @brief Static query-param credentials — a user id + api key pair carried as query
 * params. The username is stamped into @ref user_param and the password into @ref key_param of the
 * config's url_params, with no network round-trip: booru credentials are static
 * parameters that ride on every request. @see ParserProfile::authenticate
 */
struct BooruStaticParamAuth {
	std::string_view user_param; ///< url_param the username (user id) is stamped into.
	std::string_view key_param;  ///< url_param the password (api key) is stamped into.
};

/**
 * @brief The data descriptor of one booru source: its identity and routing data plus
 * a pointer to the shared @ref BooruEngine that supplies all behaviour. This is the
 * "site = data" half of the split — a concrete booru source is one of these constants
 * (built-in default) that a signed catalog can override or, bound to an already-shipped
 * engine, extend. Adding a site on an existing engine is a descriptor + a registration,
 * no new getter or parser code. @see BooruParser
 */
struct BooruSite {
	ParserMetadata info;
	ProfileMetadata profile;
	/// The Referer to attach to every media fetch (image / poster / preview), when the
	/// source hotlink-protects its media — the img host 302s a bare GET, and a Referer
	/// of the site returns the bytes. nullopt for sources that serve media to a bare
	/// GET. Site data, not engine behaviour: two sites on one engine carry their own.
	std::optional<std::string_view> media_referer;
	/// Accessor to the shared engine instance (a static per-family singleton). A
	/// function pointer, so the descriptor stays a constant expression.
	const BooruEngine& (*engine)() = nullptr;
	/// Parser-level capability flags (Parser::capabilities) — e.g. whether the
	/// source hosts adult content. A datum, since a SFW booru would clear adult_source.
	/// Lists only what the site adds: BooruParser always advertises
	/// supports_images_store on top of this, because every booru parser hands out an
	/// images getter, so a descriptor cannot forget the bit and need not repeat it.
	CapabilitiesFlags capabilities;
	/// The credential model, or nullopt for an anonymous source (reads need no login).
	std::optional<BooruStaticParamAuth> auth;

	class Check {
		friend struct BooruSite;

		Check(const Check&) = default;
		Check& operator=(const Check&) = default;
		explicit constexpr Check(const BooruSite& site) {
			if (site.info.id.empty()) throw "Parser ID must not be empty";
			if (site.profile.id.empty()) throw "Invalid profile declaration";
			if (!site.engine) throw "A booru site requires an engine";
			if (!site.profile.domains.size())
				throw "A booru site requires routing domains";
			if (site.auth && (site.auth->user_param.empty() || site.auth->key_param.empty()
			    || site.auth->user_param == site.auth->key_param))
				throw "Booru credentials require two distinct nonempty parameter names";
		}
	};
	// Keep last so the check can read every field during constexpr aggregate initialization.
	// A consteval constructor would require this subexpression to be constant on its own.
	[[no_unique_address]] Check checked{*this};
};

} // namespace aniparse::engines
