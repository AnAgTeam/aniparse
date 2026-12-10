/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/Pagination.hpp"
#include "aniparse/media/Ids.hpp"
#include "aniparse/media/MediaInfo.hpp"
#include "aniparse/media/RelatedWork.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <vector>

/*
 * The manga DATA model, split out of Manga.hpp so it can be included without the
 * getter interfaces — and therefore without coroutines, expected, or the client.
 * Manga.hpp includes this and adds the getters, so nothing else changes.
 *
 * Kept transport-free on purpose: this is the half a consumer binds to (the Swift
 * bridge imports it directly), and a header that reaches RequestTask cannot
 * be imported by Swift's clang importer at all.
 */

/**
 * @file
 * The manga data model: a manga, its translations, its chapters, its pages — the
 * values a MangaGetter returns and a consumer renders. No request hides behind any
 * field here; the getters do the fetching, these types only carry what came back.
 *
 * Two rules run through the file. An absent value (an empty string, a nullopt,
 * @c nullopt) means the source did not state it in that response,
 * never that the manga lacks it — the same struct is filled shallowly for a search
 * card and fully for a detail fetch. And identity is the opaque handle, not the
 * numbers: a chapter is addressed by MangaChapterInfo::ref(), not by its volume and
 * chapter number, which exist for display and grouping.
 */

namespace aniparse {

struct MangaGetter;

/**
 * The source's opaque identity key for a manga: a numeric ID encoded as text,
 * a slug, or another stable source-local key. Prefer the most stable part of the
 * source identity; exclude mirror hosts, mutable title text, and URL decoration
 * when a durable key is available. Never hash a slug merely to obtain a number.
 * Meaningful only within the issuing source, catalog and media kind, never
 * across parsers (@see ExternalId). Consumers must not parse it or infer ordering from it.
 * Persist the getter's serialized data to restore access, not this key alone.
 * @see MangaInfo::id
 */
using MangaID = std::string;
/**
 * The source's own id for one translation of a manga, as advertised by
 * @ref aniparse::MangaTranslationInfo::id. Meaningful only within that source, and only
 * alongside the manga it was listed for; it is what a chapter listing or a page
 * fetch is narrowed by.
 */
using MangaTranslationID = int;

struct MangaGetter;

/**
 * @see MangaType
 * The well-known publication formats. Used to build a generic @ref aniparse::MangaType
 * without hardcoding its wording.
 */
enum class DefaultMangaType {
	Manga,    ///< Commercially published Japanese comic.
	Dojinshi, ///< Self-published/fan work.
	Manhwa,   ///< Korean comic.
	Manhua,   ///< Chinese comic.
	Other     ///< Anything the set above does not name; the wording stays in @ref aniparse::MangaType::name.
};

/**
 * @brief The publication format of a manga (manga, manhwa, doujinshi, …), carried
 * as an open string for the same reason @ref AiredStatus is: a source may publish
 * formats this library does not enumerate, and folding them into "other" at parse
 * time would lose them.
 */
struct MangaType {
	/**
	 * @brief Build the type from one of the well-known formats.
	 * @param type The format to name. Implicit, so a @ref aniparse::DefaultMangaType may be
	 *             passed wherever a MangaType is expected.
	 */
	MangaType(DefaultMangaType type);

	/// The format, in the source's own wording where it has one. Display-oriented:
	/// the library does not normalize it, so a consumer that needs to branch should
	/// match leniently rather than assume a spelling.
	std::string name;
};

/**
 * @brief A future chapter a source schedules for a manga.
 *
 * This is deliberately not an @ref MangaChapterInfo — a scheduled chapter may
 * not yet exist on the source, so it has no fetchable identity or pages. Empty
 * @ref number or @ref name means the source announced only the other value or
 * only the release time.
 */
struct UpcomingChapterInfo {
	/// Chapter label exactly as the source states it, such as "104", "7.5", or
	/// "Extra". Empty = the source does not identify the scheduled chapter.
	std::string number;
	/// Scheduled chapter title. Empty = none stated; it does not repeat @ref number.
	std::string name;
	/// When this chapter is expected to be posted. @c nullopt = the source announced
	/// the chapter but not a date. @see ModelDate for date precision.
	std::optional<ModelDate> release_time;
};

/**
 * @brief Everything a source states about one manga: what it is called, who made
 * it, how it is tagged, where it stands. The data half of MangaGetter — a plain
 * value the consumer holds and renders, with no request behind any field.
 *
 * The same struct serves two fetch depths. A listing (a search result, a browse
 * card) yields it filled with only what a cheap listing endpoint carries; a full
 * fetch fills what the detail endpoint carries. So an empty string or a nullopt
 * here means "this source did not state it in this response", not "the manga does
 * not have it": a value absent from a search card can appear once the manga is
 * fetched in full.
 */
struct MangaInfo {
	/// Opaque source-local identity; numeric IDs are represented as decimal text.
	/// Use the most stable source key available, including a slug when no numeric
	/// key exists. Empty = identity unavailable in this response; never use an
	/// empty key for deduplication. Not a fetch handle (@see MangaGetter::serialize).
	MangaID id;

	/// The metadata shared with every other domain — title, description, dates, tags,
	/// series, previews, rating, external ids, and the rest. @see aniparse::MediaInfo
	MediaInfo common;

	/// Who wrote it. Its name is empty when the source credits no author (or does not
	/// carry the credit in this response); the same person is often credited as both
	/// author and artist, in which case both fields name them. @see RelatedUser
	RelatedUser author;
	/// Who drew it. Empty name = not credited here; see @ref author.
	RelatedUser artist;

	/// The list the authenticated user keeps this manga on (reading, planning, …).
	/// nullopt = the request was anonymous, the source has no lists, or the user has
	/// not filed this manga — the three are not distinguishable here. @see UserList
	std::optional<UserList> user_lists;

	/// How many chapters the source claims the manga has, when it says so up front.
	/// nullopt = it does not, and the only way to know is to page load_chapters().
	/// The source's claim: a running series' count may lag its own chapter list, and
	/// it counts the work's chapters, not the chapters this source hosts.
	std::optional<long> total_chapters;

	/// How many pages the work has, when the source states it up front — meaningful for
	/// one-shots and galleries (a booru pool, a doujin) whose whole length is one number.
	/// nullopt = the source does not report it. Distinct from @ref aniparse::MangaInfo::total_chapters — a work
	/// is a count of chapters OR, when it has none, a count of pages.
	std::optional<long> total_pages;
	/// The next scheduled chapter, when the source publishes one. It may be absent
	/// for an ongoing manga, because the library never infers a date or number from
	/// a release cadence or from its current chapter list. @see UpcomingChapterInfo
	std::optional<UpcomingChapterInfo> next_chapter;
};

/**
 * @brief One translation of a manga: the axis a chapter list is selected on before
 * chapters exist. A source that hosts several scanlations of the same work exposes
 * one of these per translation, and load_chapters() / load_chapter_pages() are narrowed
 * by its @ref id. Sources with a single translation do not expose the axis at all
 * (their MangaGetter reports load_translations as NotImplemented).
 */
struct MangaTranslationInfo {
	/// The source's handle for this translation; what a chapter listing or a page
	/// fetch is narrowed by. Meaningful only within its source and its manga.
	MangaTranslationID id;
	/// The language this translation is in, as the source labels it — a tag such as
	/// "ru-ru" or a plain language name, not normalized by the library. Empty = the
	/// source does not label it (a single-language site often does not).
	std::string language;
	/// The group/person behind the translation. Its name is empty when the source
	/// credits none. @see RelatedUser
	RelatedUser translator;
};

/**
 * @brief Identity of one chapter: everything load_chapter_pages() needs and
 * nothing else, so the call stays cheap (typically zero heap: two longs
 * plus an empty/SSO string).
 * Obtained via MangaChapterInfo::ref() and round-tripped unchanged; for
 * simple numerically-addressed sources it can also be constructed
 * directly, e.g. MangaChapterRef{ .chapter = 12 }.
 */
struct MangaChapterRef {
	/// Volume the chapter sits in; 0 = the source does not use volumes (or does not
	/// state one). Load-bearing only when @ref id is empty.
	long volume  = 0;
	/// Chapter number within the volume. 0 = unnumbered. Load-bearing only when
	/// @ref id is empty; a fractional chapter cannot be expressed here, which is one
	/// reason a source that has them addresses chapters by @ref id instead.
	long chapter = 0;
	/// Opaque handle from the getter that produced the info.
	/// Empty = the getter identifies the chapter by the numeric fields
	std::string id;
};

/**
 * @brief Everything a chapter listing states about one chapter. The item type of
 * MangaGetter::load_chapters; its @ref ref() is what fetches the chapter's pages.
 *
 * A chapter's identity is the ref, never the numbers: the numeric fields are for
 * grouping and display, and several chapters may legitimately share them.
 */
struct MangaChapterInfo {
	/// Numeric hints for grouping/ordering in UI; not the chapter's identity.
	/// Sources with fractional or unnumbered chapters ("7.5", "Extra") cannot
	/// express them losslessly here — that is what number and id are for.
	/// Volume the chapter belongs to; 0 = the source does not volume its chapters.
	long volume  = 0;
	/// Chapter number, whole part only; 0 = unnumbered (an extra, a one-shot), so it
	/// is not a usable sort key on its own. @see number
	long chapter = 0;
	/// Chapter number exactly as the source spells it: "7.5", "Extra".
	/// Empty = render from volume/chapter
	std::string number;
	/// Opaque chapter handle, understood only by the getter that produced
	/// this info; round-trips into load_chapter_pages() via ref().
	std::string id;
	/// The chapter's own title, when it has one. Empty = untitled — which is the norm;
	/// it does not contain the chapter number, so a UI shows both.
	std::string name;
	/// Translator's note or blurb attached to the chapter. Empty = none, the usual case.
	std::string description;
	/// Thumbnails for the chapter (often its first page). Empty = the source offers
	/// none. Fetch descriptors, not the chapter's pages — those come from
	/// load_chapter_pages(). @see Image
	std::vector<Image> previews;
	/// When the chapter was last edited/re-uploaded on the source; @c nullopt
	/// = not stated.
	std::optional<ModelDate> update_time;
	/// When the chapter was published on the source; @c nullopt = not stated.
	/// This is the source's posting date, not the original serialization date.
	std::optional<ModelDate> release_time;

	/**
	 * @brief Identity for the load_chapter_pages() round-trip
	 * @return The ref built from this info's numbers and opaque id. Pass it back
	 *         unchanged — the numbers alone identify a chapter only on sources that
	 *         leave @ref id empty. Cheap: nothing is fetched, the id is copied.
	 */
	[[nodiscard]] MangaChapterRef ref() const { return { .volume = volume, .chapter = chapter, .id = id }; }
};

/**
 * @brief One page of a chapter: a single fetchable image. The leaf of the manga
 * domain and the item type of MangaGetter::chapter_pages, whose page order is the
 * reading order.
 *
 * A struct rather than a bare @ref Image so a source that carries more per page
 * (dimensions, a decryption hint) can grow the type without breaking callers.
 */
struct MangaPage {
	/// The page's fetch descriptor — URL, any headers the fetch requires, and the
	/// dimensions when the source states them. Its url is never empty for a page a
	/// source actually serves. @see Image
	Image image;
};

/// Suggested presentation for a source-defined group of chapter images.
enum class MangaPageGroupPresentation {
	ContinuousPage, ///< Display consecutive vertical fragments as one logical page.
	Stack,          ///< Collapse thumbnails together while keeping images individually readable.
};

/// Absolute, zero-based half-open range within one chapter and translation.
struct MangaPageGroup {
	std::size_t begin;
	std::size_t end;
	MangaPageGroupPresentation presentation;
};

/// A contiguous batch of chapter images in reading order.
struct MangaChapterPages {
	/// Absolute position of pages.results[0] when the batch contains images.
	std::size_t first_page_index = 0;
	/// Continuation and total count refer to individual images.
	PageResults<MangaPage> pages;
	/// Complete, ordered, disjoint ranges intersecting this batch. Repeat a crossing
	/// range in each affected batch. Ungrouped images have no entry.
	std::vector<MangaPageGroup> groups;
};

} // namespace aniparse
