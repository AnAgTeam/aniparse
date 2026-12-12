// Resolve a RelatedWork destination URL with the receiving catalog's profile.
#include "ExampleClient.hpp"
#include "ExampleManga.hpp"
#include <aniparse/catalog/CatalogRootGetter.hpp>
#include <aniparse/source/ParserDeclaration.hpp>
#include <aniparse/source/ParserStore.hpp>
#include <coro/sync_wait.hpp>
#include <print>

using namespace aniparse;

class DestinationCatalog final : public CatalogRootGetter {
public:
    using CatalogRootGetter::CatalogRootGetter;
protected:
    RequestTask<CatalogEntry> parse_entry_url(RequestContext, ParsedUrl url) const override {
        if (url.path() != "/manga/first")
            co_return make_request_error(RequestErrorCode::NotFound, "Unknown example work");
        co_return std::make_unique<examples::ExampleManga>();
    }
    RequestTask<CatalogEntry> restore_entry(SerializedGetterData data, MediaKind kind) const override {
        if (kind != MediaKind::Manga || data.url != "first" || !data.params.empty())
            co_return make_request_error(RequestErrorCode::InvalidArguments, "Unknown example identity");
        co_return std::make_unique<examples::ExampleManga>();
    }
};

class DestinationParser final : public DeclaredParser<DestinationParser> {
public:
    inline static constexpr ProfileMetadata reader_profile{
        .id = "reader",
        .name = "Reader account",
        .domains = {"example.com"},
    };

    inline static constexpr auto declaration = ParserDeclaration{
        .info = {.id = "Destination", .name = "Destination"},
        .profiles = {make_profile_decl<ParserProfile>(reader_profile)},
        .catalogs = {
            make_catalog_decl<DestinationCatalog>({
                .id = "books",
                .name = "Books",
                .profile_id = reader_profile.id,
                .kinds = catalog_kinds::manga,
            }),
        },
    };

    std::optional<std::string> suggest_catalog(const ParsedUrl& url) const override {
        if (url.path() == "/manga/first") return std::string(declaration.catalogs.front().info.id);
        return std::nullopt;
    }
};

int main() {
    // As returned by another source's load_related(). It knows a URL, not the
    // destination parser's private serialized format. No foreign handle is made.
    RelatedWork related{
        .kind = MediaKind::Manga, .relation = "source", .title = "Example first",
        .destination_url = "https://legacy.example.com/manga/first",
    };
    ParserStore store;
    store.add_parser(std::make_shared<DestinationParser>());
    auto route = store.route_url(*related.destination_url);
    if (!route || !route->catalog_id) return 1;
    auto root = route->parser->make_catalog_getter(*route->catalog_id);
    auto profile = route->parser->make_profile(root->info().profile_id);
    auto context = profile->make_session(examples::make_services()).snapshot();
    // Routing is local; the registered legacy host need not resolve on the network.
    auto opened = coro::sync_wait(root->parse_url(context, std::move(route->url)));
    if (!opened || !opened->has(related.kind)) return 1;
    auto saved = coro::sync_wait(opened->manga->serialize());
    if (!saved) return 1;
    auto restored = coro::sync_wait(root->from_serialized(*saved, related.kind));
    if (!restored || !restored->manga) return 1;
    std::println("Opened and restored with parser={}, catalog={}, profile={}",
                 route->parser->identifier(), root->info().id, profile->info().id);
}
