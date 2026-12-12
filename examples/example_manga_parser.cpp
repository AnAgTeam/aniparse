#include <aniparse/catalog/PaginationRequest.hpp>
// Minimal metadata-only manga source. Copy this file and ExampleManga.hpp.
// Optional operations keep the base class's NotImplemented defaults.
#include "ExampleClient.hpp"
#include "ExampleManga.hpp"
#include <aniparse/catalog/CatalogRootGetter.hpp>
#include <aniparse/source/ParserDeclaration.hpp>
#include <coro/sync_wait.hpp>
#include <print>

using namespace aniparse;

class ExampleCatalog final : public CatalogRootGetter {
public:
    using CatalogRootGetter::CatalogRootGetter;
protected:
    RequestTask<PageResults<CatalogEntry>> latest_items(RequestContext, GetFilters paging) const override {
        PageResults<CatalogEntry> page;
        page.total_count = 1; // The fixture contains exactly one work.
        if (offset_from(paging).value() == 0 && paging.limit != 0)
            page.results.push_back(std::make_unique<examples::ExampleManga>());
        co_return page;
    }
    RequestTask<CatalogEntry> restore_entry(SerializedGetterData data, MediaKind kind) const override {
        if (kind != MediaKind::Manga || data.url != "first" || !data.params.empty())
            co_return make_request_error(RequestErrorCode::InvalidArguments, "Unknown manga identity");
        co_return std::make_unique<examples::ExampleManga>(data.url);
    }
};

class ExampleParser final : public DeclaredParser<ExampleParser> {
public:
    inline static constexpr auto declaration = ParserDeclaration{
        .info = {.id = "Example", .name = "Example"},
        .profiles = {make_profile_decl<ParserProfile>(examples::default_profile)},
        .catalogs = {
            make_catalog_decl<ExampleCatalog>({
                .id = "main",
                .name = "Manga",
                .profile_id = examples::default_profile.id,
                .kinds = catalog_kinds::manga,
            }),
        },
    };
};

int main() {
    ExampleParser parser;
    auto catalog = parser.catalogs().front();
    auto profile = parser.make_profile(catalog.profile_id);
    auto context = profile->make_session(examples::make_services()).snapshot();
    auto root = parser.make_catalog_getter(catalog.id);
    // root and the returned item stay alive through their member coroutine calls.
    auto page = coro::sync_wait(root->latest(context, {}));
    if (!page || page->results.empty()) return 1;
    auto& manga = page->results.front().manga;
    auto info = coro::sync_wait(manga->load_info(context));
    if (!info) return 1;
    std::println("{}: {}", info->id, info->common.title);

    // Persist this blob with parser.identifier(), catalog.id and MediaKind::Manga.
    auto saved = coro::sync_wait(manga->serialize());
    if (!saved) return 1;
    auto restored = coro::sync_wait(root->from_serialized(*saved, MediaKind::Manga));
    if (!restored || !restored->manga) return 1;
    if (page->next) return 1;
    std::println("Restored getter; next page is empty.");
}
