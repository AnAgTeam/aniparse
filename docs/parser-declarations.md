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
    inline static constexpr auto declaration = ParserDeclaration{
        .info = {
            .id = "Example",
            .name = "Example",
        },
        .profiles = {make_profile_decl<ParserProfile>(profile)},
        .catalogs = {
            make_catalog_decl<MyCatalog>({
                .id = "manga",
                .name = "Manga",
                .profile_id = "main",
                .kinds = catalog_kinds::manga,
            }),
        },
    };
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
can likewise supply `CatalogMetadata declaration` for `make_catalog_decl<MyCatalog>()`.

Use `update_profile_decl<T>` or `update_catalog_decl<T>` to reuse the same
factory and inherit omitted fields from `T::declaration`. Each supplied field
replaces that whole field, including an explicitly empty list or capability set.

```cpp
// Inside the parser, when these behavior types supply static defaults.
inline static constexpr ProfileMetadataPatch<MyProfile> mirror_patch{
    .id = "alternate",
    .mirrors = {"https://mirror.example.org/api/"},
};
inline static constexpr auto declaration = ParserDeclaration{
    .info = {.id = "Example"},
    .profiles = {make_profile_decl<MyProfile>(), update_profile_decl<MyProfile>(mirror_patch)},
    .catalogs = {update_catalog_decl<MyCatalog>({.profile_id = "alternate"})},
};
```

A new nonempty domain or mirror list needs static backing storage, as in
`mirror_patch` above. A patch with only strings backed by literals or an empty
list can be passed inline, for example `update_profile_decl<MyProfile>({.mirrors = {}})`.

The parser owns the table entries. Catalog/profile IDs remain independent, and
several catalogs may reference one profile. Full mirror URLs may contain paths.
Domains are routing declarations, not mirror URLs; they are gathered from all
profiles. Runtime settings and remote overrides still resolve through profile
sessions and `RequestContext`.

## Validation and ownership

A constexpr `ParserDeclaration` validates its fields during aggregate initialization: the parser ID must be nonempty, profile and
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

## Sites sharing a booru engine

Declare an `inline static constexpr engines::BooruSite site` in the concrete parser class. Its `info` describes
the parser, and `profile` contains the persisted profile ID, routing domains and
API mirrors. The same descriptor selects the engine, media Referer, capabilities
and optional credential parameter names.

```cpp
class ExampleParser final : public engines::DeclaredBooruParser<ExampleParser> {
public:
    inline static constexpr engines::BooruSite site{
        .info = {.id = "Example", .name = "Example"},
        .profile = {.id = default_profile_id, .name = "Default", .domains = {"example.org"}},
        .engine = &example::engine,
    };
};

edit.add_parser(std::make_shared<ExampleParser>());
```

The site validates its fields when its constexpr descriptor is initialized, even without registration.
The adapter generates a single profile factory and an empty catalog table.
Compilation checks the parser and profile IDs, engine pointer, routing domains,
and distinct nonempty credential parameter names when auth is enabled.
A site may leave its built-in mirrors empty and obtain its API base URL from profile
overrides or an explicit session mirror. Routing, profile configuration,
authentication and image getter creation share the implementation in `BooruParser.cpp`.
