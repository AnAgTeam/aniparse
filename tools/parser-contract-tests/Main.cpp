#include "Runner.hpp"

#include "LiveClient.hpp"
#include "catch_amalgamated.hpp"

#include <aniparse/runtime/RuntimeServices.hpp>

#include <algorithm>
#include <iostream>

namespace aniparse::contract_tests {
namespace {

Selection selected;

void print_sources(const ParserStore& store) {
    for (const auto& parser : store.parsers()) {
        std::cout << parser->identifier();
        for (const auto& catalog : parser->catalogs()) {
            std::cout << ' ' << catalog.id;
        }
        std::cout << '\n';
    }
}

} // namespace

const Selection& selection() {
    return selected;
}

RequestContext make_context() {
    auto services = std::make_shared<RuntimeServices>();
    services->client = test::make_live_client();
    return selected.profile->make_session(std::move(services)).snapshot();
}

int run(int argc, char** argv) {
    std::string parser_id;
    std::string catalog_id;
    bool list_sources = false;
    Catch::Session session;
    using Catch::Clara::Opt;
    session.cli(session.cli()
        | Opt(parser_id, "id")["--parser"]("Registered parser identifier")
        | Opt(catalog_id, "id")["--catalog"]("Catalog identifier for a parser with multiple catalogs")
        | Opt(selected.url, "url")["--url"]("Open this title or image container instead of the default sample")
        | Opt(selected.query, "text")["--query"]("Search text instead of the default sample query")
        | Opt(list_sources)["--list-sources"]("List registered parsers and catalogs"));
    if (const int code = session.applyCommandLine(argc, argv); code != 0) {
        return code;
    }
    const auto& config = session.configData();
    if (config.showHelp || config.libIdentify || config.listTests || config.listTags
        || config.listReporters || config.listListeners) {
        return session.run();
    }

    ParserStore store;
    std::vector<Sample> samples;
    register_sources(store, samples);
    if (list_sources) {
        print_sources(store);
        return 0;
    }
    selected.parser = store.find_by_key(parser_id);
    if (!selected.parser) {
        std::cerr << "Pass a registered --parser. Use --list-sources for available IDs.\n";
        return 2;
    }
    const auto catalogs = selected.parser->catalogs();
    if (catalog_id.empty() && catalogs.size() == 1) {
        catalog_id = catalogs.front().id;
    }
    if (!catalog_id.empty()) {
        selected.catalog = selected.parser->make_catalog_getter(catalog_id);
    } else if (catalogs.empty()) {
        selected.images = selected.parser->make_images_getter();
    }
    if (!selected.catalog && !selected.images) {
        std::cerr << "Select a valid --catalog for " << parser_id << ".\n";
        return 2;
    }
    const auto profile_id = selected.catalog ? std::string_view(selected.catalog->info().profile_id) : default_profile_id;
    selected.profile = selected.parser->make_profile(profile_id);
    if (!selected.profile) {
        std::cerr << "Could not create profile " << profile_id << " for " << parser_id << ".\n";
        return 2;
    }
    const auto sample = std::ranges::find_if(samples, [&](const Sample& candidate) {
        return candidate.parser == parser_id && candidate.catalog == catalog_id;
    });
    if (sample != samples.end()) {
        selected.sample = *sample;
        if (selected.query.empty()) {
            selected.query = sample->query;
        }
    }
    if (!selected.url.empty()) {
        const auto route = store.route_url(selected.url);
        if (!route || route->parser != selected.parser ||
            (selected.catalog ? route->catalog_id != catalog_id : route->catalog_id.has_value())) {
            std::cerr << "The URL does not belong to the selected parser and catalog.\n";
            return 2;
        }
    }
    std::cout << "Parser " << parser_id << ", profile " << profile_id;
    if (selected.catalog) {
        std::cout << ", catalog " << catalog_id;
    }
    std::cout << '\n';
    return session.run();
}

} // namespace aniparse::contract_tests

int main(int argc, char** argv) {
    return aniparse::contract_tests::run(argc, argv);
}
