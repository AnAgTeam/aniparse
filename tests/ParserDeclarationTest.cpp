#include "catch_amalgamated.hpp"
#include "TestRequestContext.hpp"
#include <aniparse/source/overrides/MirrorSource.hpp>
#include <aniparse/source/ParserDeclaration.hpp>
using namespace aniparse;
namespace {
class ProfileBehavior final : public ParserProfile {
public:
    using ParserProfile::ParserProfile;
    inline static constexpr ProfileMetadata declaration{
        .id = "shared",
        .name = "Shared",
        .domains = {"example.org"},
        .mirrors = {"https://example.org/api/"},
        .canonical_base_url = "https://example.org",
    };
};
class CatalogBehavior : public CatalogRootGetter {
public:
    using CatalogRootGetter::CatalogRootGetter;
    inline static constexpr CatalogMetadata declaration{
        .id = "manga",
        .name = "Manga",
        .profile_id = "shared",
        .kinds = catalog_kinds::manga,
        .capabilities = {.reading = true},
    };
};
class Example final : public DeclaredParser<Example> {
public:
    inline static constexpr auto declaration = make_parser_decl(
        ParserMetadata{.id = "Example",
        .name = "Example",
        .primary_language = "en"},
        std::array{make_profile_decl<ProfileBehavior>()},
        std::array{
            make_catalog_decl<CatalogBehavior>(),
            update_catalog_decl<CatalogBehavior>({
                .id = "anime",
                .name = "Anime",
                .kinds = catalog_kinds::anime,
                .capabilities = {.watching = true},
            })});
};
constexpr ProfileMetadataPatch<ProfileBehavior> mirror_patch{.mirrors = {"https://mirror.org/api/"}};
constexpr auto alternate = update_profile_decl<ProfileBehavior>(mirror_patch);
static_assert(alternate.info.id == ProfileBehavior::declaration.id);
static_assert(*alternate.info.domains.begin() == "example.org");
static_assert(*alternate.info.mirrors.begin() == "https://mirror.org/api/");
constexpr auto cleared = update_profile_decl<ProfileBehavior>({.id = "offline", .mirrors = {}});
static_assert(cleared.info.id == "offline" && cleared.info.mirrors.size() == 0);
static_assert(cleared.info.name == "Shared" && cleared.info.canonical_base_url == "https://example.org");
static_assert(*ProfileBehavior::declaration.mirrors.begin() == "https://example.org/api/");
static_assert(!update_catalog_decl<CatalogBehavior>({.capabilities = {}}).info.capabilities.reading);

class OverrideOnly final : public DeclaredParser<OverrideOnly> {
public:
    inline static constexpr auto declaration = ParserDeclaration{
        .info = {.id = "OverrideOnly"},
        .profiles = {cleared},
    };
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
    CHECK(manga->info().capabilities.reading);
    CHECK_FALSE(anime->info().capabilities.reading);
    CHECK(anime->info().capabilities.watching);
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

TEST_CASE("A profile without built-in mirrors resolves its override on the next snapshot", "[declaration]") {
    auto services = test_services();
    auto profile = OverrideOnly{}.make_profile("offline");
    REQUIRE(profile);
    auto session = profile->make_session(services);
    CHECK(session.snapshot().base_url().empty());

    MirrorSource::ProfileMirrors mirrors{{{"OverrideOnly", "offline"}, {"https://remote.example"}}};
    auto source = std::make_shared<const MirrorSource>(
        std::map<std::string, std::vector<std::string>, std::less<>>{}, std::move(mirrors), MirrorSource::ProfileOrigins{});
    services->overrides->store(std::make_shared<const OverridesState>(std::move(source)));
    CHECK(session.snapshot().base_url() == "https://remote.example");
    REQUIRE(session.set_mirror("https://custom.example"));
    CHECK(session.snapshot().base_url() == "https://custom.example");
}
