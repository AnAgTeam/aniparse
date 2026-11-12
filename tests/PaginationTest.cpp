#include "catch_amalgamated.hpp"
#include <aniparse/catalog/PaginationRequest.hpp>
#include <limits>
using namespace aniparse;

TEST_CASE("Page addresses preserve exact sizes across hint changes", "[pagination]") {
    auto first = sized_page({.limit = 50}, 20, 100);
    REQUIRE(first);
    CHECK(first->number == 1);
    CHECK(first->page_size == 50);
    GetFilters next{.from = following_page(*first), .limit = 10};
    auto second = sized_page(next, 20, 100);
    REQUIRE(second);
    CHECK(second->number == 2);
    CHECK(second->page_size == 50);
    auto direct = sized_page({.from = PagePosition{6, 50}}, 20, 100);
    REQUIRE(direct);
    CHECK(direct->number == 6);
    CHECK_FALSE(sized_page({.from = PagePosition{2, 101}}, 20, 100));
    CHECK_FALSE(sized_page({.from = PagePosition{2, std::nullopt}}, 20, 100));
    CHECK_FALSE(sized_page({.from = PagePosition{0, 50}}, 20, 100));
    CHECK_FALSE(sized_page({.from = OffsetPosition{50}}, 20, 100));
    CHECK_FALSE(sized_page({.from = CursorPosition{"opaque"}}, 20, 100));
}

TEST_CASE("Source-owned pages ignore size hints without inventing a stride", "[pagination]") {
    auto page = source_page({.from = PagePosition{6}, .limit = 1});
    REQUIRE(page);
    CHECK(page->number == 6);
    CHECK_FALSE(page->page_size);
    CHECK_FALSE(source_page({.from = PagePosition{6, 50}}));
    CHECK_FALSE(source_page({.from = PagePosition{0}}));
    CHECK_FALSE(source_page({.from = OffsetPosition{0}}));
    CHECK_FALSE(source_page({.limit = 0}));
}

TEST_CASE("Offset continuation advances over consumed rows, not surviving cards", "[pagination]") {
    PageResults<int> batch{.results = {42}};
    finish_offset(batch, 100, 3, true);
    REQUIRE(batch.next);
    CHECK(std::get<OffsetPosition>(*batch.next).offset == 103);
    CHECK_FALSE(batch.total_count);
    CHECK(offset_from({.from = OffsetPosition{250}}).value() == 250);
    CHECK_FALSE(offset_from({.from = PagePosition{1}}));
    CHECK_FALSE(offset_from({.from = OffsetPosition{std::numeric_limits<std::size_t>::max()}}));
}

TEST_CASE("Empty filtered batches may continue and nonempty final batches may end", "[pagination]") {
    PageResults<int> filtered;
    finish_offset(filtered, 0, 30, true);
    CHECK(filtered.results.empty());
    CHECK(filtered.next.has_value());
    PageResults<int> final{.results = {1, 2}};
    CHECK_FALSE(final.next);
    PageResults<int> exhausted;
    finish_offset(exhausted, 30, 0, false);
    CHECK_FALSE(exhausted.next);
}

TEST_CASE("Initial size hints clamp without narrowing huge unsigned values", "[pagination]") {
    CHECK(sized_page({.limit = 1000}, 20, 100)->page_size == 100);
    CHECK(sized_page({}, 20, 100)->page_size == 20);
    CHECK_FALSE(sized_page({.limit = 0}, 20, 100));
}

TEST_CASE("Page completion distinguishes metadata, unknown ends and filtered batches", "[pagination]") {
    PageResults<int> known{.results = {1, 2, 3}, .total_count = 23};
    finish_page(known, PagePosition{2, 20}, 3);
    CHECK_FALSE(known.next);
    PageResults<int> unknown{.results = {1, 2, 3}};
    finish_page(unknown, PagePosition{2}, 3);
    REQUIRE(unknown.next);
    CHECK(std::get<PagePosition>(*unknown.next).number == 3);
    PageResults<int> empty;
    finish_page(empty, PagePosition{3}, 0);
    CHECK_FALSE(empty.next);
    finish_page(empty, PagePosition{3}, 5);
    CHECK(empty.next.has_value());
    finish_page(empty, PagePosition{3}, 5, false);
    CHECK_FALSE(empty.next);
}
