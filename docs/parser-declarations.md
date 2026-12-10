# Declarative parser prototype

`ParserDeclaration.hpp` provides an optional implementation of the existing
`Parser` interface. An author writes an inline static constexpr declaration in
the parser class and derives from `DeclaredParser<ConcreteParser>`. The adapter
implements identity, presentation, domains, profile/catalog enumeration and
factories. URL classification and source-specific behavior remain ordinary methods.

```cpp
class Example final : public DeclaredParser<Example> {
public:
    inline static constexpr ProfileMetadata profile{
        .id = "main",
        .name = "Default",
        .domains = {"example.org"},
        .mirrors = {"https://example.org/api/"},
        .canonical_base_url = "https://example.org",
    };
    inline static constexpr auto declaration = make_parser_decl(
        ParserMetadata{
            .id = "Example",
            .name = "Example",
        },
        std::array{make_profile_decl<ParserProfile>(profile)},
        std::array{
            make_catalog_decl<MyCatalog>(CatalogMetadata{
                .id = "manga",
                .name = "Manga",
                .profile_id = "main",
                .kinds = catalog_kinds::manga,
            }),
        });
};
```

`MyCatalog` is a complete concrete `CatalogRootGetter` subclass accepting
`CatalogInfo`. One implementation can appear in several catalog declarations.
Profile behavior accepts `ProfileInfo` and may implement configuration and
authentication. It may be final: the factory constructs that exact type, with no
additional derived wrapper. The factory binds the declared mirrors and canonical
address into ParserProfile before returning it. Base address accessors read those
static defaults. A behavior class can put
its defaults in `static constexpr ProfileMetadata declaration`, allowing
`make_profile_decl<Behavior>()` without an explicit argument. Catalog behavior
can likewise supply `CatalogMetadata declaration`.

The parser owns the table entries. Catalog/profile IDs remain independent, and
several catalogs may reference one profile. Full mirror URLs may contain paths.
Domains are routing declarations, not mirror URLs; they are gathered from all
profiles. Runtime settings and remote overrides still resolve through profile
sessions and `RequestContext`.

## Validation and ownership

`make_parser_decl` is consteval: the parser ID must be nonempty, profile and
catalog IDs must be nonempty and unique in their respective tables, and each
catalog must name a declared profile. Factory helpers check inheritance and
constructibility. Unknown runtime IDs return nullptr through the existing API.
Factories return fresh unique_ptr objects. Before publishing an object, the
runtime adapter binds the selected metadata into its private base state, so a
constructor cannot substitute another public identity.

The tables own their entries, but strings and initializer lists borrow storage.
Initialize `ProfileMetadata` directly as a static constexpr aggregate: its
`.domains = {...}` and `.mirrors = {...}` backing arrays then have static lifetime.
The helper copies that existing declaration; copying does not extend lifetime.
Do not create a nonempty list inside a temporary passed to `make_profile_decl`:
its backing array expires at the end of the expression, and the constexpr
result is rejected. String views must also refer to static, immutable storage.
The runtime mirrors accessor exposes a span over the same static array.
Constant evaluation does not validate URL syntax or routing semantics; fixtures
must still test those. Parser IDs are checked for collisions by the consumer's
registry, not by an individual declaration. `suggest_catalog` remains runtime
behavior and must select an existing catalog.

Artwork declarations accept a constexpr `EmbeddedImage` directly:

```cpp
.icon = detail::parser_artwork("kitsu/assets/icon.png"),
```

With `STATIC_HEADER` enabled on `aniparse_embed_images`, the generated header
contains external byte-array declarations and a small constexpr descriptor table.
The consteval lookup rejects unknown keys at compilation. Actual encoded bytes
are defined only in the generated .cpp; they are neither copied into consumers
nor read during constant evaluation. CMake installs the generated header with
the public headers. Existing runtime lookups remain available for embedding
calls without `STATIC_HEADER`, such as dynamic demo asset keys.

`ArtworkDeclaration` also accepts a metadata-only callback for resource values
that cannot be expressed as a static image. Callbacks must not perform I/O.

## Prototype scope and compilation

Demo and Kitsu demonstrate the adapter. Kitsu reuses one getter class for two
catalogs sharing a profile, including its existing request headers and artwork.
The existing virtual interface and owning Info types remain compatible:
`Parser::identifier()` still returns std::string, and `ParserInfo` remains display
metadata. The static ID lives in ParserMetadata for this prototype. A global
migration of ID return types is a separate change.

Only small factory thunks and the CRTP constructor are instantiated per source.
Enumeration, lookup and identity binding live in ParserDeclaration.cpp.
Compile-failure tests cover duplicate IDs, unknown profile references and empty
parser IDs. Runtime tests cover shared profiles, independent ownership and
identity binding. Public concrete parser headers now include concrete getter
headers for the generated factories; this has a measurable compile-time cost.
Keeping concrete parser definitions behind registration functions is a possible
follow-up if that cost matters to consumers.

Profile address accessors remain virtual for compatibility with existing profiles.
Declarative profiles inherit the base accessors rather than overriding them;
legacy implementations continue to supply their addresses through overrides.
The bound address views borrow static declaration storage and remain valid after
the parser is destroyed. ProfileSession still copies its binding data, preserving
session isolation and the existing runtime override behavior.
