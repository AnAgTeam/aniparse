#include <aniparse/engines/booru/BooruParser.hpp>
using namespace aniparse;
constexpr ProfileMetadata profile_info{
    .id = "main",
    .domains = {"example.org"},
    .mirrors = {"https://example.org/api/"},
};
constexpr auto profile = make_profile_decl<ParserProfile>(profile_info);
static_assert(profile.info.domains.begin()[0] == "example.org");
static_assert(profile.info.mirrors.begin()[0] == "https://example.org/api/");
constexpr auto catalog = make_catalog_decl<CatalogRootGetter>(CatalogMetadata{.id = "manga",
.profile_id = "main"});
#if DECLARATION_INVALID_CASE == 1
constexpr auto declaration = ParserDeclaration{
    .info = {.id = "Example"},
    .profiles = {profile, profile},
    .catalogs = {catalog},
};
#elif DECLARATION_INVALID_CASE == 2
constexpr auto declaration = ParserDeclaration{
    .info = {.id = "Example"},
    .profiles = {profile},
    .catalogs = {catalog, catalog},
};
#elif DECLARATION_INVALID_CASE == 3
constexpr auto declaration = ParserDeclaration{
    .info = {.id = "Example"},
    .profiles = {profile},
    .catalogs = {make_catalog_decl<CatalogRootGetter>(CatalogMetadata{.id = "manga",
    .profile_id = "missing"})},
};
#elif DECLARATION_INVALID_CASE == 4
constexpr auto declaration = ParserDeclaration{
    .info = {},
    .profiles = {profile},
    .catalogs = {catalog},
};
#elif DECLARATION_INVALID_CASE == 5
// The helper cannot prolong a temporary initializer-list backing array.
constexpr auto dangling = make_profile_decl<ParserProfile>(ProfileMetadata{
    .id = "main",
    .domains = {"example.org"},
});
#else
constexpr auto declaration = ParserDeclaration{
    .info = {.id = "Example"},
    .profiles = {profile},
    .catalogs = {catalog},
};
#endif

namespace booru_test {
using namespace aniparse::engines;
const BooruEngine& engine();
class ExampleParser final : public DeclaredBooruParser<ExampleParser> {
public:
    inline static constexpr BooruSite site{
        .info = {.id = "Images"},
        .profile = {
            .id = "main",
#if DECLARATION_INVALID_CASE != 7
            .domains = {"example.org"},
#endif
        },
#if DECLARATION_INVALID_CASE != 6
        .engine = &engine,
#endif
#if DECLARATION_INVALID_CASE == 8
        .auth = BooruStaticParamAuth{"key", "key"},
#endif
    };
};
// No parser instantiation: invalid sites must already fail above.
}

#if DECLARATION_INVALID_CASE == 9 || DECLARATION_INVALID_CASE == 10
constexpr ParserDeclaration<1, 1> bypass{
    .info = {.id = "Bypass"},
    .profiles = {profile},
    .catalogs = {catalog},
#if DECLARATION_INVALID_CASE == 9
    .checked = {},
#else
    .checked = declaration.checked,
#endif
};
#elif DECLARATION_INVALID_CASE == 11 || DECLARATION_INVALID_CASE == 12
constexpr engines::BooruSite bypass{
    .info = booru_test::ExampleParser::site.info,
    .profile = booru_test::ExampleParser::site.profile,
    .engine = &booru_test::engine,
#if DECLARATION_INVALID_CASE == 11
    .checked = {},
#else
    .checked = booru_test::ExampleParser::site.checked,
#endif
};
#elif DECLARATION_INVALID_CASE == 13
using Checked = decltype(declaration.checked);
constexpr auto bypass = Checked{};
#elif DECLARATION_INVALID_CASE == 14
using Checked = decltype(booru_test::ExampleParser::site.checked);
constexpr auto bypass = Checked{};
#elif DECLARATION_INVALID_CASE == 0
constexpr auto image_source = ParserDeclaration{
    .info = {.id = "Images"},
    .profiles = {profile},
};
constexpr std::array profile_table{profile};
constexpr std::array catalog_table{catalog};
constexpr ParserMetadata metadata{.id = "Example"};
static_assert(ParserDeclaration{metadata, profile_table, catalog_table}.catalogs.size() == 1);
static_assert(ParserDeclaration{metadata, {profile}, catalog_table}.catalogs.size() == 1);
static_assert(ParserDeclaration{metadata, profile_table, {catalog}}.catalogs.size() == 1);
static_assert(ParserDeclaration{metadata, {profile}, {}}.catalogs.empty());
static_assert(ParserDeclaration{metadata, profile_table, {}}.catalogs.empty());
static_assert(ParserDeclaration{metadata, profile_table}.catalogs.empty());
static_assert(image_source.catalogs.empty());
static_assert(declaration.catalogs.size() == 1);
constexpr auto copied_declaration = declaration;
constexpr auto copied_site = booru_test::ExampleParser::site;
static_assert(copied_declaration.info.id == "Example");
static_assert(copied_site.info.id == "Images");
#endif
