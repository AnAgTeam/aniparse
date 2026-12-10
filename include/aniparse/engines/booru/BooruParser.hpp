/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/engines/booru/BooruSite.hpp"

namespace aniparse::engines {

/**
 * @brief A booru parser driven entirely by a @ref BooruSite descriptor: identity and
 * routing come from the site's data, all behaviour from the site's engine. One
 * implementation serves every booru source — a concrete parser is this class bound to a
 * site constant (see the thin per-site subclasses). The site reference must outlive the
 * parser (site descriptors are static constants).
 */
class BooruParser : public DeclarationParser {
public:
	/**
	 * @copydoc aniparse::Parser::valid_for_url
	 */
	bool valid_for_url(const ParsedUrl& url) const override;
	/**
	 * @brief What the source declares it can do.
	 * The descriptor's own flags plus supports_images_store, which is always set: a
	 * booru parser hands out an images getter unconditionally (@see make_images_getter),
	 * so the bit follows from the engine rather than from a descriptor that could
	 * forget it.
	 * @return The site's capability flags, with the image-library bit added
	 */
	ParserCapabilities capabilities() const override;

	std::unique_ptr<ImagesGetter> make_images_getter() const override;

protected:
	BooruParser(const BooruSite& site, const ParserDeclaration<1, 0>& declaration);
	static std::unique_ptr<ParserProfile> make_site_profile(ProfileInfo info, const BooruSite& site);

private:
	const BooruSite& site_;
};

/// Bind a concrete parser's static site to the shared booru implementation.
template<class Derived>
class DeclaredBooruParser : public BooruParser {
	inline static constexpr ParserDeclaration<1, 0> declaration{
	    .info = Derived::site.info,
	    .profiles = {ProfileDeclaration{Derived::site.profile, [](ProfileInfo info) {
		    return make_site_profile(std::move(info), Derived::site);
	    }}},
	};

protected:
	DeclaredBooruParser() : BooruParser(Derived::site, declaration) {}
};

} // namespace aniparse::engines
