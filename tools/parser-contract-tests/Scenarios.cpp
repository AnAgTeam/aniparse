#include "Runner.hpp"

#include "CoroTest.hpp"

namespace aniparse::contract_tests {
namespace {

constexpr std::size_t batch_hint = 5;

template <class T>
T require_result(Result<T> result, std::string_view operation) {
    INFO(operation);
    INFO((result ? "request completed" : result.error().message));
    REQUIRE(result);
    return std::move(*result);
}

RequestTask<CatalogEntry> open_title(RequestContext context) {
    const auto& source = selection();
    if (!source.url.empty()) {
        auto url = ParsedUrl::parse(source.url);
        REQUIRE(url);
        co_return co_await source.catalog->parse_url(std::move(context), std::move(*url));
    }
    co_return co_await source.catalog->from_serialized(
        {.url = std::string(source.sample.handle)}, source.sample.kind);
}

bool has_title() {
    const auto& source = selection();
    return source.catalog && (!source.url.empty() || !source.sample.handle.empty());
}

template <class Getter>
coro::task<void> check_info(const Getter& getter, RequestContext context) {
    auto info = require_result(co_await getter.load_info(context), "load title metadata");
    CHECK_FALSE(info.id.empty());
    CHECK_FALSE(info.common.title.empty());
    const auto& source = selection();
    if (source.url.empty() && !source.sample.expected_id.empty()) {
        CHECK(info.id == source.sample.expected_id);
    }
}

template <class Getter>
coro::task<void> check_serialization(const Getter& getter) {
    auto identity = require_result(co_await getter.serialize(), "serialize search result");
    CHECK_FALSE(identity.url.empty());
}

template <class Root>
coro::task<void> check_continuation(const Root& root, RequestContext context) {
    auto first = require_result(co_await root.latest(context, {.limit = batch_hint}), "load first latest batch");
    if (first.next) {
        auto second = require_result(
            co_await root.latest(context, {.from = first.next, .limit = batch_hint}),
            "load latest batch at returned continuation");
        if (second.next) {
            CHECK(*second.next != *first.next);
        }
    }
}

} // namespace

CORO_TEST_CASE("Search returns usable item handles", "[search]") {
    const auto& source = selection();
    if (source.query.empty()) {
        SKIP("This source requires --query for search");
    }
    CAPTURE(source.query);
    const SearchRequestQuery query{.query = source.query};
    auto context = make_context();
    if (source.catalog) {
        auto page = require_result(co_await source.catalog->search(context, query, {.limit = batch_hint}), "search catalog");
        REQUIRE_FALSE(page.results.empty());
        const auto& item = page.results.front();
        REQUIRE_FALSE(item.empty());
        if (item.manga) {
            co_await check_serialization(*item.manga);
        }
        if (item.anime) {
            co_await check_serialization(*item.anime);
        }
    } else {
        auto page = require_result(co_await source.images->search(context, query, {.limit = batch_hint}), "search image containers");
        REQUIRE_FALSE(page.results.empty());
        REQUIRE(page.results.front());
        co_await check_serialization(*page.results.front());
    }
}

CORO_TEST_CASE("Latest follows the source continuation", "[pagination]") {
    const auto& source = selection();
    auto context = make_context();
    if (source.catalog) {
        co_await check_continuation(*source.catalog, context);
    } else {
        co_await check_continuation(*source.images, context);
    }
}

CORO_TEST_CASE("Opening a title loads its metadata", "[metadata]") {
    if (!has_title()) {
        SKIP("Select a title URL with --url");
    }
    const auto& source = selection();
    CAPTURE(source.url, source.sample.handle);
    auto context = make_context();
    auto entry = require_result(co_await open_title(context), "open title");
    REQUIRE_FALSE(entry.empty());
    if (entry.manga) {
        co_await check_info(*entry.manga, context);
    }
    if (entry.anime) {
        co_await check_info(*entry.anime, context);
    }
}

CORO_TEST_CASE("A chapter from the live chapter list opens its pages", "[chapters]") {
    const auto& source = selection();
    if (!has_title() || !source.catalog->info().capabilities.reading ||
        (source.url.empty() && source.sample.kind != MediaKind::Manga)) {
        SKIP("Select a readable manga title");
    }
    CAPTURE(source.url, source.sample.handle);
    auto context = make_context();
    auto title = require_result(co_await open_title(context), "open manga");
    REQUIRE(title.manga);
    auto chapters = require_result(co_await title.manga->load_chapters(context, {}, std::nullopt), "load chapter list");
    REQUIRE_FALSE(chapters.results.empty());
    const auto& chapter = chapters.results.front();
    CAPTURE(chapter.id);
    REQUIRE_FALSE(chapter.id.empty());
    auto pages = require_result(
        co_await title.manga->load_chapter_pages(context, chapter.ref(), {}, std::nullopt), "load chapter pages");
    REQUIRE_FALSE(pages.pages.results.empty());
    REQUIRE_FALSE(pages.pages.results.front().image.variants.empty());
    CHECK_FALSE(pages.pages.results.front().image.variants.front().url.empty());
}

CORO_TEST_CASE("An episode from the live episode list opens its sources", "[episodes]") {
    const auto& source = selection();
    if (!has_title() || !source.catalog->info().capabilities.watching ||
        (source.url.empty() && source.sample.kind != MediaKind::Anime)) {
        SKIP("Select a watchable anime title");
    }
    CAPTURE(source.url, source.sample.handle);
    auto context = make_context();
    auto title = require_result(co_await open_title(context), "open anime");
    REQUIRE(title.anime);
    auto episodes = require_result(co_await title.anime->load_episodes(context, {}, std::nullopt), "load episode list");
    REQUIRE_FALSE(episodes.results.empty());
    auto sources = require_result(
        co_await title.anime->load_episode_sources(context, episodes.results.front().ref(), {}, std::nullopt),
        "load episode sources");
    CHECK_FALSE(sources.results.empty());
}

CORO_TEST_CASE("Opening an image container returns media items", "[images]") {
    const auto& source = selection();
    if (!source.images || source.url.empty()) {
        SKIP("Select an image-container URL with --url");
    }
    auto context = make_context();
    auto url = ParsedUrl::parse(source.url);
    REQUIRE(url);
    auto container = require_result(co_await source.images->parse_url(context, std::move(*url)), "open image container");
    REQUIRE(container);
    auto items = require_result(co_await container->items(context, {.limit = batch_hint}), "load media items");
    CHECK_FALSE(items.results.empty());
}

} // namespace aniparse::contract_tests
