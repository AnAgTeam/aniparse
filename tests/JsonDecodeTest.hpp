#pragma once
#include <aniparse/json/Decode.hpp>

namespace decode_test {
// Diagnostic regression cases explicitly choose their policy so they exercise
// the same behavior regardless of either default JSON build policy.
template<class T, class Context = std::nullptr_t>
auto diagnose(const boost::json::value& input, const Context& context = {}) {
    return aniparse::json::decode<T>(input,
        std::tuple<const Context&, aniparse::json::Diagnostics>{context, {}});
}
}
