#include "aniparse/source/ParserDeclaration.hpp"

namespace aniparse {
DeclarationParser::DeclarationParser(ParserMetadata info,
    std::span<const ProfileDeclaration> profiles, std::span<const CatalogDeclaration> catalogs)
    : metadata_(info), profiles_(profiles), catalogs_(catalogs) {}

ParserInfo DeclarationParser::info() const {
    return {
        .name = std::string(metadata_.name),
        .primary_language = std::string(metadata_.primary_language),
        .banner = metadata_.banner.resource(),
    };
}
std::string DeclarationParser::identifier() const { return std::string(metadata_.id); }
void DeclarationParser::emplace_domains(EmplaceDomainsSink& sink) const {
    for (const auto& profile : profiles_)
        for (const auto domain : profile.info.domains) sink.add_domain(domain);
}
std::vector<ProfileInfo> DeclarationParser::profile_descriptors() const {
    std::vector<ProfileInfo> result;
    result.reserve(profiles_.size());
    for (const auto& profile : profiles_)
        result.push_back({std::string(profile.info.id), std::string(profile.info.name)});
    return result;
}
std::vector<CatalogInfo> DeclarationParser::catalog_descriptors() const {
    std::vector<CatalogInfo> result;
    result.reserve(catalogs_.size());
    for (const auto& entry : catalogs_) {
        const auto& value = entry.info;
        result.push_back({
            .id = std::string(value.id),
            .name = std::string(value.name),
            .kinds = value.kinds,
            .capabilities = value.capabilities,
            .profile_id = std::string(value.profile_id),
            .icon = value.icon.resource(),
        });
    }
    return result;
}
std::unique_ptr<ParserProfile> DeclarationParser::make_profile_impl(ProfileInfo info) const {
    for (const auto& profile : profiles_) {
        if (profile.info.id != info.id) continue;
        auto result = profile.factory(info);
        if (result) {
            result->info_ = std::move(info);
            result->declared_mirrors_ = {
                profile.info.mirrors.begin(),
                profile.info.mirrors.size(),
            };
            result->declared_canonical_base_url_ = profile.info.canonical_base_url;
        }
        return result;
    }
    return nullptr;
}
std::unique_ptr<CatalogRootGetter> DeclarationParser::make_catalog_getter_impl(CatalogInfo info) const {
    for (const auto& catalog : catalogs_) {
        if (catalog.info.id != info.id) continue;
        auto result = catalog.factory(info);
        if (result) result->info_ = std::move(info);
        return result;
    }
    return nullptr;
}
} // namespace aniparse
