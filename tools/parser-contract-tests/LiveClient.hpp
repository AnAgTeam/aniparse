/*
 * Copyright (C) 2026 Toilettrauma
 */
#pragma once
#include <aniparse/net/HttpClient.hpp>
#include <aniparse/net/backends/curl/CurlHttpClient.hpp>
#include <aniparse/net/backends/urlsession/UrlSessionHttpClient.hpp>

#include <chrono>
#include <memory>
#include <stdexcept>

namespace aniparse::test {

// Every test gets a fresh transport/session and uncached responses. A bounded
// request deadline and no transport retries keep manual diagnostics predictable.
inline std::shared_ptr<HttpClient> make_live_client() {
    std::shared_ptr<HttpClient> client;
#if defined(ANIPARSE_CURL_BACKEND) && ANIPARSE_CURL_BACKEND
    client = std::make_shared<CurlHttpClient>();
#elif defined(ANIPARSE_NSURLSESSION_BACKEND) && ANIPARSE_NSURLSESSION_BACKEND
    client = std::make_shared<UrlSessionHttpClient>();
#else
    throw std::runtime_error("Live checks require a configured HTTP backend");
#endif
    constexpr auto request_timeout = std::chrono::seconds{20};
    client->set_config(HttpClientConfig{
        .max_retries = 0,
        .timeout = request_timeout,
        .flags = http_client_flags::verify_ssl,
    });
    return client;
}

} // namespace aniparse::test
