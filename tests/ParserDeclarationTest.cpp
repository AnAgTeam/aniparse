#include "catch_amalgamated.hpp"
#include <aniparse/source/ParserDeclaration.hpp>
using namespace aniparse;
namespace {
class ProfileBehavior final : public ParserProfile {
public:
    using ParserProfile::ParserProfile;
};
class CatalogBehavior : public CatalogRootGetter {
public:
    using CatalogRootGetter::CatalogRootGetter;
};
class Example final : public DeclaredParser<Example> {
public:
    inline static constexpr ProfileMetadata profile{
        .id = "shared",
        .name = "Shared",
        .domains = {"example.org"},
        .mirrors = {"https://example.org/api/"},
        .canonical_base_url = "https://example.org",
    };
    inline static constexpr auto declaration = make_parser_decl(
        ParserMetadata{.id = "Example",
        .name = "Example",
        .primary_language = "en"},
        std::array{make_profile_decl<ProfileBehavior>(profile)},
        std::array{
            make_catalog_decl<CatalogBehavior>(CatalogMetadata{
                .id = "manga",
                .name = "Manga",
                .profile_id = "shared",
                .kinds = catalog_kinds::manga}),
            make_catalog_decl<CatalogBehavior>(CatalogMetadata{
                .id = "anime",
                .name = "Anime",
                .profile_id = "shared",
                .kinds = catalog_kinds::anime})});
};
struct Domains final : EmplaceDomainsSink {
    std::vector<std::string> values;
    void add_domain(std::string_view value) override { values.emplace_back(value); }
};
// Constructors deliberately ignore the selected metadata. The core must bind
// the authoritative identity before publishing either object to the consumer.
struct WrongProfile final : ParserProfile {
    explicit WrongProfile(ProfileInfo) : ParserProfile({"wrong", "Wrong"}) {}
};
struct WrongCatalog : CatalogRootGetter {
    explicit WrongCatalog(CatalogInfo) : CatalogRootGetter({.id = "wrong",
    .profile_id = "wrong"}) {}
};
class Bound final : public DeclaredParser<Bound> {
public:
    inline static constexpr auto declaration = make_parser_decl(
        ParserMetadata{.id = "Bound"},
        std::array{make_profile_decl<WrongProfile>(ProfileMetadata{.id = "shared"})},
        std::array{make_catalog_decl<WrongCatalog>(CatalogMetadata{.id = "selected",
        .profile_id = "shared"})});
};
}

TEST_CASE("Declarative catalogs share profile settings and reuse a getter type", "[declaration]") {
    Example parser;
    CHECK(parser.identifier() == "Example");
    CHECK(parser.info().primary_language == "en");
    REQUIRE(parser.profiles().size() == 1);
    REQUIRE(parser.catalogs().size() == 2);
    auto manga = parser.make_catalog_getter("manga");
    auto anime = parser.make_catalog_getter("anime");
    REQUIRE(manga);
    REQUIRE(anime);
    CHECK(manga->info().id == "manga");
    CHECK(anime->info().id == "anime");
    CHECK(manga->info().profile_id == anime->info().profile_id);
    CHECK(manga->info().kinds.has(catalog_kinds::manga));
    CHECK(anime->info().kinds.has(catalog_kinds::anime));
    auto first = parser.make_profile("shared");
    auto second = parser.make_profile("shared");
    REQUIRE(first);
    REQUIRE(second);
    CHECK(first.get() != second.get());
    CHECK(typeid(*first) == typeid(ProfileBehavior));
    REQUIRE(first->mirrors().size() == 1);
    CHECK(first->mirrors()[0] == "https://example.org/api/");
    CHECK(first->canonical_base_url() == "https://example.org");
    Domains domains;
    parser.emplace_domains(domains);
    REQUIRE(domains.values.size() == 1);
    CHECK(domains.values[0] == "example.org");
    CHECK_FALSE(parser.make_profile("missing"));
    CHECK_FALSE(parser.make_catalog_getter("missing"));
}

TEST_CASE("Declared identities are bound by the core and survive parser destruction", "[declaration]") {
    auto profile = Bound{}.make_profile("shared");
    auto catalog = Bound{}.make_catalog_getter("selected");
    REQUIRE(profile);
    REQUIRE(catalog);
    CHECK(profile->info().id == "shared");
    CHECK(catalog->info().id == "selected");
    CHECK(catalog->info().profile_id == "shared");
    auto configured = Example{}.make_profile("shared");
    REQUIRE(configured);
    CHECK(configured->mirrors()[0] == "https://example.org/api/");
    CHECK(configured->canonical_base_url() == "https://example.org");
}
