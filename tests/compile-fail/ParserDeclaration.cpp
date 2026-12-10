#include <aniparse/source/ParserDeclaration.hpp>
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
constexpr auto declaration = make_parser_decl(ParserMetadata{.id = "Example"},
    std::array{profile, profile}, std::array{catalog});
#elif DECLARATION_INVALID_CASE == 2
constexpr auto declaration = make_parser_decl(ParserMetadata{.id = "Example"},
    std::array{profile}, std::array{catalog, catalog});
#elif DECLARATION_INVALID_CASE == 3
constexpr auto declaration = make_parser_decl(ParserMetadata{.id = "Example"}, std::array{profile},
    std::array{make_catalog_decl<CatalogRootGetter>(CatalogMetadata{.id = "manga",
    .profile_id = "missing"})});
#elif DECLARATION_INVALID_CASE == 4
constexpr auto declaration = make_parser_decl(ParserMetadata{}, std::array{profile}, std::array{catalog});
#elif DECLARATION_INVALID_CASE == 5
// The helper cannot prolong a temporary initializer-list backing array.
constexpr auto dangling = make_profile_decl<ParserProfile>(ProfileMetadata{
    .id = "main",
    .domains = {"example.org"},
});
#else
constexpr auto declaration = make_parser_decl(ParserMetadata{.id = "Example"}, std::array{profile}, std::array{catalog});
#endif
