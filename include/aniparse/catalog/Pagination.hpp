/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include <cstddef>
#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <variant>

namespace aniparse {
/// Signed local element count used by parser implementations.
using pageoff = std::ptrdiff_t;
/// No preference for the response batch size.
inline constexpr size_t page_no_limit = static_cast<size_t>(-1);

/// A directly addressable zero-based element offset.
struct OffsetPosition {
    std::size_t offset = 0;
    friend bool operator==(const OffsetPosition&, const OffsetPosition&) = default;
};

/**
 * @brief A directly addressable one-based source page.
 *
 * page_size is part of the address, not the number of returned rows. When set,
 * the source must use that exact supported size, ignoring a new limit hint.
 * When absent, source-owned page boundaries ignore limit. A short response
 * does not establish the page size. Clients may construct page addresses.
 */
struct PagePosition {
    std::size_t number = 1;
    std::optional<std::size_t> page_size;
    friend bool operator==(const PagePosition&, const PagePosition&) = default;
};

/// Source-owned durable token; clients pass it back unchanged.
struct CursorPosition {
    std::string token;
    friend bool operator==(const CursorPosition&, const CursorPosition&) = default;
};

/// A source-native address, valid only for the same operation, query and profile.
using ListingPosition = std::variant<OffsetPosition, PagePosition, CursorPosition>;

/**
 * @brief An untruncated source batch with an explicit continuation.
 *
 * All fetched rows are returned. Consumers buffer unused rows instead of
 * refetching them. Missing next means exhausted; an empty batch with next may
 * be continued. The optional total is an exact source-reported count, not a
 * count inferred from the returned rows. Persist rows and next together.
 */
template <typename T, typename Container = std::vector<T>>
struct PageResults {
    Container results;
    std::optional<ListingPosition> next;
    std::optional<std::size_t> total_count;
};

/**
 * @brief One ordering of paged results: an open key plus a direction.
 * Keys are open strings so a source can expose orderings the core does
 * not know about; common ones are named in sort_keys.
 * @see sort_keys
 */
struct SortOrder {
	/// The ordering to sort by, e.g. sort_keys::popularity. Open vocabulary: an
	/// endpoint declares the keys it accepts in its SupportedSorts table.
	std::string key;
	/// Most sources default to descending, so it is the default here too
	bool ascending = false;

	/// Two orders are the same iff they name the same key in the same direction.
	friend bool operator==(const SortOrder&, const SortOrder&) = default;
};

/**
 * @brief Declares which directions an endpoint supports for one sort key.
 * Both directions can be offered at once; a key that supports neither is simply
 * not listed in the SupportedSorts table.
 */
struct SortDescriptor {
	/// Whether the endpoint can return this key's order ascending.
	bool ascending  = false;
	/// Whether the endpoint can return this key's order descending — the common
	/// case ("most popular first"), hence the default.
	bool descending = true;
};

/// Sort declaration of one endpoint (search/latest/...), key -> directions
using SupportedSorts = std::map<std::string, SortDescriptor, std::less<>>;

/**
 * @brief Source-native pagination and ordering.
 *
 * Missing from starts a new traversal. limit is a positive batch-size hint,
 * never permission to truncate a fetched response. A page address owns its
 * size independently of limit. Changing the query, sort or profile starts a
 * new traversal; saved cursors may expire and cannot be silently restarted.
 */
struct GetFilters {
    std::optional<ListingPosition> from;
    size_t limit = page_no_limit;
    std::optional<SortOrder> sort;
};

/**
 * @brief Resolve GetFilters::limit into a concrete item count.
 * Every parser needs the same two source-specific numbers to turn an open-ended
 * limit into a request: what the endpoint gives when asked for nothing, and the
 * most it will give at all.
 * @param filters  The caller's window, read for its limit.
 * @param cap      Largest item count the endpoint accepts (its maximum page size).
 * @param fallback Item count to use when the caller stated no limit.
 * @return @p fallback when the caller left the limit unset (page_no_limit),
 *         otherwise the requested limit clamped to @p cap. All in item units.
 */
[[nodiscard]] inline pageoff clamp_limit(const GetFilters& filters, pageoff cap,
                                         pageoff fallback) noexcept {
    const auto safe_cap = static_cast<std::size_t>(std::max<pageoff>(0, cap));
    const auto wanted = filters.limit == page_no_limit
        ? static_cast<std::size_t>(std::max<pageoff>(0, fallback)) : filters.limit;
    return static_cast<pageoff>(std::min(wanted, safe_cap));
}
} // namespace aniparse

/**
 * Namespace for default sort keys
 * @see SortOrder
 */
namespace aniparse::sort_keys {
/// Order by popularity over the item's whole life, however the source measures it.
inline constexpr std::string_view popularity   = "popularity";
/// Order by score/rating.
inline constexpr std::string_view rating       = "rating";
/// Order by view count.
inline constexpr std::string_view views        = "views";
/// Order by title, alphabetically in the source's own collation.
inline constexpr std::string_view title        = "title";
/// Order by release time — when the item was actually published.
inline constexpr std::string_view release_time = "rel_time";
/// Order by update time — when the item last changed (a new chapter, an edit).
inline constexpr std::string_view update_time  = "upd_time";
/// Order by download count.
inline constexpr std::string_view downloads    = "downloads";
/// Order by author name.
inline constexpr std::string_view author       = "author";

/// Popularity over a trailing window ("popular today"), usually descending-only
inline constexpr std::string_view popularity_hour  = "popularity_hour";
/// Popularity over the last day. @see popularity_hour
inline constexpr std::string_view popularity_day   = "popularity_day";
/// Popularity over the last week. @see popularity_hour
inline constexpr std::string_view popularity_week  = "popularity_week";
/// Popularity over the last month. @see popularity_hour
inline constexpr std::string_view popularity_month = "popularity_month";
/// Popularity over the last year. @see popularity_hour
inline constexpr std::string_view popularity_year  = "popularity_year";
} // namespace aniparse::sort_keys
