# Parser declarations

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

The declaration owns its fixed-size tables. Write `.profiles = {...}` and
`.catalogs = {...}` to deduce their sizes, or supply existing `std::array`
tables. At least one profile is required. Image-only sources can omit
`.catalogs` or write `.catalogs = {}`. Multiple catalogs can select one profile.

`make_profile_decl<T>(metadata)` and `make_catalog_decl<T>(metadata)` use the
entire supplied metadata object. Use the update helpers for partial replacements.
For example, an inline patch with `.id = "alternate"` inherits all addresses.
A patch with `.mirrors = {}` clears the built-in mirrors. The request snapshot
resolves the selected session URL first, then the effective mirrors from
profile overrides or built-in settings. With no available base, `base_url()`
is empty. Domains are bare routing hosts, and mirror URLs may include API paths.

## Validation and ownership

Initializing a `constexpr ParserDeclaration` checks the parser ID, nonempty
profile and catalog IDs, uniqueness within each table, non-null factories and
each catalog's reference to a declared profile. An invalid declaration fails
compilation even if its parser is never registered. When parser sets are
combined at runtime, `ParserStore::Edit::add_parser()` rejects a repeated parser
ID across the combined set.

The factory helpers check inheritance and constructibility. Each runtime
factory call for a known ID returns a fresh `std::unique_ptr`. The adapter binds
the selected metadata before returning it. Unknown IDs return `nullptr`.

The tables own their entries, but strings and initializer lists borrow storage.
Initialize `ProfileMetadata` directly as a static constexpr aggregate: its
`.domains = {...}` and `.mirrors = {...}` backing arrays then have static lifetime.
The helper copies that existing declaration; copying does not extend lifetime.
Do not create a nonempty list inside a temporary passed to `make_profile_decl`:
its backing array expires at the end of the expression, and the constexpr
result is rejected. String views must also refer to static, immutable storage.
The runtime mirrors accessor exposes a span over the same static array.
Constant evaluation does not validate URL syntax or routing semantics; fixtures
must still test those. `suggest_catalog` remains runtime
behavior and must select an existing catalog.

Artwork declarations accept a constexpr `EmbeddedImage` directly:

```cpp
.icon = detail::parser_artwork("kitsu/icon"),
```

Declare the mapping in CMake with `KEYED_FILES kitsu/icon=kitsu/assets/icon.webp`.
Use `<parser_slug>/<asset_name>` for artwork IDs, for example `kitsu/banner`
or `kitsu/manga_icon` when a catalog has distinct artwork.

With `STATIC_HEADER` enabled on `aniparse_embed_images`, the generated header
contains external byte-array declarations and a small constexpr descriptor table.
The consteval lookup rejects unknown keys at compilation. Actual encoded bytes
are defined only in the generated .cpp; they are neither copied into consumers
nor read during constant evaluation. CMake installs the generated header with
the public headers. Existing runtime lookups remain available for embedding
calls without `STATIC_HEADER`, such as dynamic demo asset keys.

`ArtworkDeclaration` also accepts a metadata-only callback for resource values
that cannot be expressed as a static image. Callbacks must not perform I/O.

## Runtime implementation

`DeclaredParser<T>` passes the concrete class's static tables to
`DeclarationParser`. Enumeration, ID lookup and metadata binding are shared in
`ParserDeclaration.cpp`. The concrete getter and profile types must be complete
where their factories are generated. Runtime profiles can borrow the static
address lists after the parser is destroyed. Each session owns its binding and
resolves overrides through its request snapshots.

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
