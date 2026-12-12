#pragma once
#include <chrono>
#include <memory>

namespace aniparse {

/// A fetch result and its exclusive in-memory freshness deadline.
/// An elapsed deadline serves the current attempt only.
template<class T>
struct PublishedValue {
    std::shared_ptr<const T> value;
    std::chrono::steady_clock::time_point fresh_until = std::chrono::steady_clock::time_point::max();

    bool fresh() const noexcept {
        return value && (fresh_until == std::chrono::steady_clock::time_point::max()
                         || std::chrono::steady_clock::now() < fresh_until);
    }
};

} // namespace aniparse
