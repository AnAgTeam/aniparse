#pragma once

#include <aniparse/catalog/CatalogRootGetter.hpp>
#include <aniparse/images/ImagesGetter.hpp>
#include <aniparse/source/ParserStore.hpp>

#include <vector>

namespace aniparse::contract_tests {

struct Sample {
    std::string_view parser;
    std::string_view catalog;
    std::string_view handle;
    MediaKind kind = MediaKind::Manga;
    std::string_view expected_id;
    std::string_view query;
};

struct Selection {
    std::shared_ptr<Parser> parser;
    std::unique_ptr<CatalogRootGetter> catalog;
    std::unique_ptr<ImagesGetter> images;
    std::unique_ptr<ParserProfile> profile;
    Sample sample;
    std::string url;
    std::string query;
};

const Selection& selection();
RequestContext make_context();
void register_sources(ParserStore& store, std::vector<Sample>& samples);

} // namespace aniparse::contract_tests
