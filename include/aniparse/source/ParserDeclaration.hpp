#pragma once
#include "aniparse/source/Parser.hpp"
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include <array>
#include <concepts>
#include <initializer_list>

namespace aniparse {
/// Artwork available as static encoded bytes or through a metadata-only callback.
class ArtworkDeclaration {
public:
    constexpr ArtworkDeclaration() = default;
    constexpr ArtworkDeclaration(EmbeddedImage image) : image_(image) {}
    constexpr ArtworkDeclaration(std::optional<ImageResource> (*resolve)()) : resolve_(resolve) {}
    std::optional<ImageResource> resource() const {
        if (image_) return ImageResource{*image_};
        return resolve_ ? resolve_() : std::nullopt;
    }
private:
    std::optional<EmbeddedImage> image_;
    std::optional<ImageResource> (*resolve_)() = nullptr;
};

/// Static parser identity and presentation; all views borrow static storage.
struct ParserMetadata {
    std::string_view id;
    std::string_view name;
    std::string_view primary_language;
    ArtworkDeclaration banner;
};

/// Built-in profile settings. Initialize this aggregate directly in static storage
/// so braced initializer-list backing arrays live as long as the declaration.
struct ProfileMetadata {
    std::string_view id;
    std::string_view name;
    std::initializer_list<std::string_view> domains;
    std::initializer_list<std::string_view> mirrors;
    std::string_view canonical_base_url;
};

/// Static catalog identity, profile reference and presentation.
struct CatalogMetadata {
    std::string_view id;
    std::string_view name;
    std::string_view profile_id;
    CatalogKinds kinds;
    CatalogCapabilities capabilities;
    ArtworkDeclaration icon;
};

/// A profile declaration with a generated concrete factory.
struct ProfileDeclaration {
    ProfileMetadata info;
    std::unique_ptr<ParserProfile> (*factory)(ProfileInfo);
};

/// A catalog declaration with a generated concrete factory.
struct CatalogDeclaration {
    CatalogMetadata info;
    std::unique_ptr<CatalogRootGetter> (*factory)(CatalogInfo);
};

/**
 * @brief Bind profile behavior to static settings, without constructing a profile.
 * @tparam T Concrete profile behavior constructible from ProfileInfo.
 * @param info Static settings; defaults to T::declaration.
 * List backing arrays must belong to a directly initialized static aggregate.
 * @return A declaration creating a fresh profile on every factory call.
 */
template<class T>
consteval ProfileDeclaration make_profile_decl(ProfileMetadata info = T::declaration) {
    static_assert(std::derived_from<T, ParserProfile>,
                  "Profile behavior must derive from ParserProfile");
    static_assert(std::constructible_from<T, ProfileInfo>, "Profile behavior must accept ProfileInfo");
    return {info, +[](ProfileInfo selected) -> std::unique_ptr<ParserProfile> {
        return std::make_unique<T>(std::move(selected));
    }};
}

/**
 * @brief Bind catalog metadata to a concrete getter, without constructing it.
 * @tparam T Concrete getter constructible from CatalogInfo.
 * @param info Static metadata; defaults to T::declaration.
 * @return A declaration creating a fresh getter on every factory call.
 */
template<class T>
consteval CatalogDeclaration make_catalog_decl(CatalogMetadata info = T::declaration) {
    static_assert(std::derived_from<T, CatalogRootGetter> && std::constructible_from<T, CatalogInfo>,
                  "Catalog behavior must derive from CatalogRootGetter and accept CatalogInfo");
    return {info, +[](CatalogInfo selected) -> std::unique_ptr<CatalogRootGetter> {
        return std::make_unique<T>(std::move(selected));
    }};
}

/// Fields omitted from a patch retain the profile's static defaults.
/// Directly initialize patches with new nonempty address lists in static storage.
template<class T>
struct ProfileMetadataPatch {
    std::string_view id = T::declaration.id;
    std::string_view name = T::declaration.name;
    std::initializer_list<std::string_view> domains = T::declaration.domains;
    std::initializer_list<std::string_view> mirrors = T::declaration.mirrors;
    std::string_view canonical_base_url = T::declaration.canonical_base_url;
};

/// Fields omitted from a patch retain the catalog getter's static defaults.
template<class T>
struct CatalogMetadataPatch {
    std::string_view id = T::declaration.id;
    std::string_view name = T::declaration.name;
    std::string_view profile_id = T::declaration.profile_id;
    CatalogKinds kinds = T::declaration.kinds;
    CatalogCapabilities capabilities = T::declaration.capabilities;
    ArtworkDeclaration icon = T::declaration.icon;
};

/// Bind the profile factory to its defaults with the supplied field replacements.
template<class T>
consteval ProfileDeclaration update_profile_decl(ProfileMetadataPatch<T> patch) {
    return make_profile_decl<T>({
        .id = patch.id,
        .name = patch.name,
        .domains = patch.domains,
        .mirrors = patch.mirrors,
        .canonical_base_url = patch.canonical_base_url,
    });
}

/// Bind the catalog factory to its defaults with the supplied field replacements.
template<class T>
consteval CatalogDeclaration update_catalog_decl(CatalogMetadataPatch<T> patch) {
    return make_catalog_decl<T>({
        .id = patch.id,
        .name = patch.name,
        .profile_id = patch.profile_id,
        .kinds = patch.kinds,
        .capabilities = patch.capabilities,
        .icon = patch.icon,
    });
}

template<std::size_t Profiles, std::size_t Catalogs = 0>
struct ParserDeclaration;

namespace detail {
/// Empty last member that validates the preceding aggregate fields during initialization.
class ParserDeclarationCheck {
    template<std::size_t, std::size_t>
    friend struct aniparse::ParserDeclaration;

    ParserDeclarationCheck(const ParserDeclarationCheck&) = default;
    ParserDeclarationCheck& operator=(const ParserDeclarationCheck&) = default;
    explicit constexpr ParserDeclarationCheck(
        const ParserMetadata& info, std::span<const ProfileDeclaration> profiles,
        std::span<const CatalogDeclaration> catalogs) {
        if (info.id.empty()) throw "Parser ID must not be empty";
        for (std::size_t i = 0; i < profiles.size(); ++i) {
            if (profiles[i].info.id.empty() || !profiles[i].factory) throw "Invalid profile declaration";
            for (std::size_t j = 0; j < i; ++j)
                if (profiles[i].info.id == profiles[j].info.id) throw "Duplicate profile ID";
        }
        for (std::size_t i = 0; i < catalogs.size(); ++i) {
            if (catalogs[i].info.id.empty() || !catalogs[i].factory) throw "Invalid catalog declaration";
            for (std::size_t j = 0; j < i; ++j)
                if (catalogs[i].info.id == catalogs[j].info.id) throw "Duplicate catalog ID";
            bool found = false;
            for (const auto& profile : profiles) found |= profile.info.id == catalogs[i].info.profile_id;
            if (!found) throw "Catalog references an undeclared profile";
        }
    }
};
} // namespace detail

/// Owned fixed-size tables; their string views and address lists borrow static data.
template<std::size_t Profiles, std::size_t Catalogs>
struct ParserDeclaration {
    static_assert(Profiles > 0, "A parser must declare at least one profile");

    ParserMetadata info;
    std::array<ProfileDeclaration, Profiles> profiles;
    std::array<CatalogDeclaration, Catalogs> catalogs{};
    // Keep last so the check can read every field during constexpr aggregate initialization.
    // A consteval constructor would require this subexpression to be constant on its own.
    [[no_unique_address]] detail::ParserDeclarationCheck checked{info, profiles, catalogs};
};

// Array references deduce bounds from braced entries. The std::array overloads
// also accept existing tables and give an omitted or empty catalog list size zero.
template<std::size_t P, std::size_t C>
ParserDeclaration(ParserMetadata, const ProfileDeclaration (&)[P], const CatalogDeclaration (&)[C])
    -> ParserDeclaration<P, C>;

template<std::size_t P, std::size_t C = 0>
ParserDeclaration(ParserMetadata, const ProfileDeclaration (&)[P], std::array<CatalogDeclaration, C> = {})
    -> ParserDeclaration<P, C>;

template<std::size_t P, std::size_t C>
ParserDeclaration(ParserMetadata, std::array<ProfileDeclaration, P>, const CatalogDeclaration (&)[C])
    -> ParserDeclaration<P, C>;

template<std::size_t P, std::size_t C = 0>
ParserDeclaration(ParserMetadata, std::array<ProfileDeclaration, P>, std::array<CatalogDeclaration, C> = {})
    -> ParserDeclaration<P, C>;

/**
 * @brief Validate static identities and cross-references during compilation.
 * @param info Parser identity and presentation.
 * @param profiles Nonempty profile table.
 * @param catalogs Catalog table; may be empty for image-container sources.
 * @return Validated declaration; invalid declarations fail constant evaluation.
 */
template<std::size_t P, std::size_t C>
consteval auto make_parser_decl(ParserMetadata info, std::array<ProfileDeclaration, P> profiles,
                               std::array<CatalogDeclaration, C> catalogs) {
    return ParserDeclaration<P, C>{info, profiles, catalogs};
}

/// Runtime implementation shared by every declarative parser.
class DeclarationParser : public Parser {
public:
    ~DeclarationParser() override = default;
    ParserInfo info() const final;
    std::string identifier() const final;
    void emplace_domains(EmplaceDomainsSink& sink) const final;
protected:
    DeclarationParser(const DeclarationParser&) = default;
    DeclarationParser(DeclarationParser&&) = default;
    DeclarationParser& operator=(const DeclarationParser&) = default;
    DeclarationParser& operator=(DeclarationParser&&) = default;
    /**
     * @brief Bind static declaration tables; they must outlive this parser.
     * @param info Static parser metadata.
     * @param profiles Validated profile declarations in static storage.
     * @param catalogs Validated catalog declarations in static storage.
     */
    DeclarationParser(ParserMetadata info, std::span<const ProfileDeclaration> profiles,
                      std::span<const CatalogDeclaration> catalogs);
    std::vector<ProfileInfo> profile_descriptors() const final;
    std::vector<CatalogInfo> catalog_descriptors() const final;
    std::unique_ptr<ParserProfile> make_profile_impl(ProfileInfo info) const final;
    std::unique_ptr<CatalogRootGetter> make_catalog_getter_impl(CatalogInfo info) const final;
private:
    ParserMetadata metadata_;
    std::span<const ProfileDeclaration> profiles_;
    std::span<const CatalogDeclaration> catalogs_;
};

/// Adapt a class with an inline static constexpr declaration to the Parser interface.
template<class Derived>
class DeclaredParser : public DeclarationParser {
public:
    ~DeclaredParser() override = default;
protected:
    DeclaredParser(const DeclaredParser&) = default;
    DeclaredParser(DeclaredParser&&) = default;
    DeclaredParser& operator=(const DeclaredParser&) = default;
    DeclaredParser& operator=(DeclaredParser&&) = default;
    DeclaredParser() : DeclarationParser(Derived::declaration.info,
        Derived::declaration.profiles, Derived::declaration.catalogs) {}
};
} // namespace aniparse
