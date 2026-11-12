#pragma once
#include "aniparse/catalog/Pagination.hpp"
#include "aniparse/utility/Result.hpp"
#include <limits>

namespace aniparse {
/**
 * @brief Validate and extract a direct element address.
 * @param filters Request, with absent position meaning offset zero.
 * @return Offset representable by the parser's signed index, or InvalidArguments.
 */
inline Result<pageoff> offset_from(const GetFilters& filters) {
    if (filters.limit == 0) {
        return make_request_error(RequestErrorCode::InvalidArguments, "Batch size must be positive");
    }
    if (!filters.from) return pageoff{0};
    const auto* position = std::get_if<OffsetPosition>(&*filters.from);
    if (!position || position->offset > static_cast<std::size_t>(std::numeric_limits<pageoff>::max())) {
        return make_request_error(RequestErrorCode::InvalidArguments, "Expected a supported element offset");
    }
    return static_cast<pageoff>(position->offset);
}

/**
 * @brief Validate a page with source-owned boundaries.
 * @param filters Request; limit does not change the source's page boundaries.
 * @return One-based page address, or InvalidArguments.
 */
inline Result<PagePosition> source_page(const GetFilters& filters) {
    if (filters.limit == 0) return make_request_error(RequestErrorCode::InvalidArguments, "Batch size must be positive");
    if (!filters.from) return PagePosition{};
    const auto* page = std::get_if<PagePosition>(&*filters.from);
    if (!page || page->number == 0 || page->page_size || page->number >= static_cast<std::size_t>(std::numeric_limits<pageoff>::max())) {
        return make_request_error(RequestErrorCode::InvalidArguments, "Expected a source-sized page");
    }
    return *page;
}

/**
 * @brief Resolve a configurable page size once, preserving explicit addresses.
 * @param filters Request; limit is consulted only without an explicit position.
 * @param fallback Default request size.
 * @param maximum Largest supported request size.
 * @return Page address with an exact size, or InvalidArguments.
 */
inline Result<PagePosition> sized_page(const GetFilters& filters, std::size_t fallback, std::size_t maximum) {
    if (filters.limit == 0 || fallback == 0 || fallback > maximum) {
        return make_request_error(RequestErrorCode::InvalidArguments, "Invalid page size");
    }
    if (!filters.from) {
        return PagePosition{1, filters.limit == page_no_limit ? fallback : std::min(filters.limit, maximum)};
    }
    const auto* page = std::get_if<PagePosition>(&*filters.from);
    if (!page || page->number == 0 || page->number >= static_cast<std::size_t>(std::numeric_limits<pageoff>::max()) ||
        !page->page_size || *page->page_size == 0 || *page->page_size > maximum) {
        return make_request_error(RequestErrorCode::InvalidArguments, "Expected a page with a supported exact size");
    }
    return *page;
}

/**
 * @brief Advance a validated page without changing its boundaries.
 * @param page Validated source page.
 * @return The next page address.
 */
inline ListingPosition following_page(PagePosition page) {
    ++page.number;
    return page;
}

/**
 * @brief Finish a page using source continuation metadata or a trustworthy total.
 * @tparam T Returned entry type.
 * @param result Batch to finish.
 * @param page Validated source address.
 * @param consumed Source row count before card filtering.
 * @param has_more Optional explicit source end marker.
 */
template<class T>
void finish_page(PageResults<T>& result, PagePosition page, std::size_t consumed,
                 std::optional<bool> has_more = std::nullopt) {
    bool more = consumed != 0;
    if (result.total_count && page.page_size) {
        const auto total = *result.total_count;
        more = consumed != 0 && total != 0 && page.number < (total - 1) / *page.page_size + 1;
    }
    if (has_more) more = *has_more;
    result.next = more ? std::optional<ListingPosition>(following_page(page)) : std::nullopt;
}

/**
 * @brief Finish an offset batch using consumed source rows, including filtered rows.
 * @tparam T Returned entry type.
 * @param result Batch to finish.
 * @param from Validated starting offset.
 * @param consumed Number of source rows consumed.
 * @param has_more Whether the source may have more rows.
 */
template<class T>
void finish_offset(PageResults<T>& result, pageoff from, std::size_t consumed, bool has_more) {
    result.next.reset();
    if (has_more && consumed != 0) result.next = OffsetPosition{static_cast<std::size_t>(from) + consumed};
}
} // namespace aniparse
