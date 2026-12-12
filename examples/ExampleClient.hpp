#pragma once
#include "aniparse/source/ParserDeclaration.hpp"
#include "aniparse/net/backends/curl/CurlHttpClient.hpp"

namespace aniparse::examples {

#ifndef ANIPARSE_CURL_BACKEND
// Offline examples need a context for parsing/caching, but make no HTTP calls.
class OfflineClient final : public HttpClient {
public:
	RequestTask<HttpResponse> do_request(ConfiguredGetRequest) override {
		co_return make_request_error(RequestErrorCode::NotImplemented, "No HTTP backend selected");
	}
	RequestTask<HttpResponse> do_request(ConfiguredPostRequest) override {
		co_return make_request_error(RequestErrorCode::NotImplemented, "No HTTP backend selected");
	}
	RequestTask<HttpResponse> do_request(ConfiguredPostMultipartRequest) override {
		co_return make_request_error(RequestErrorCode::NotImplemented, "No HTTP backend selected");
	}
	void apply_client_config(HttpClientConfig) override {}
	std::shared_ptr<CookieJar> make_cookie_jar() override { return nullptr; }
};
#endif

inline std::shared_ptr<HttpClient> make_client() {
#ifdef ANIPARSE_CURL_BACKEND
	return std::make_shared<CurlHttpClient>();
#else
	return std::make_shared<OfflineClient>();
#endif
}

inline std::shared_ptr<RuntimeServices> make_services() {
    auto services = std::make_shared<RuntimeServices>();
    services->client = make_client();
    return services;
}

inline constexpr ProfileMetadata default_profile{
    .id = default_profile_id,
    .name = "Default",
};

// Parsing-only tutorials bind their session through the ordinary profile factory.
class FixtureParser final : public DeclaredParser<FixtureParser> {
public:
    inline static constexpr auto declaration = ParserDeclaration{
        .info = {.id = "Example", .name = "Example"},
        .profiles = {make_profile_decl<ParserProfile>(default_profile)},
    };
};

inline std::unique_ptr<ParserProfile> make_profile() {
    return FixtureParser{}.make_profile(default_profile_id);
}

} // namespace aniparse::examples
