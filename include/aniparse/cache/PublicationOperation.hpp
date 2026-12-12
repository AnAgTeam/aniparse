#pragma once
#include "aniparse/detail/PublishedFlight.hpp"

#include <optional>
#include <type_traits>
#include <utility>

namespace aniparse {

template<class T> class Republishable;

// A movable, single-use operation. Only the immovable awaiter lends its
// callable to the shared coroutine, after reaching its final address.
template<class T, class Fetch>
class [[nodiscard]] PublicationOperation {
    struct FetchAwaiter final : detail::PublicationFetch {
        Fetch callable;
        std::optional<std::invoke_result_t<Fetch&>> child;

        explicit FetchAwaiter(Fetch&& fetch) : callable(std::move(fetch)) {}

        bool await_ready() override {
            child.emplace(callable());
            return child->operator co_await().await_ready();
        }

        std::coroutine_handle<> await_suspend(Parent parent) noexcept override {
            return child->operator co_await().await_suspend(parent);
        }

        Result<PublishedValue<void>> await_resume() override {
            auto result = std::move(*child).operator co_await().await_resume();
            if (!result) return unexpected(std::move(result).error());
            if constexpr (std::is_same_v<std::invoke_result_t<Fetch&>, RequestTask<PublishedValue<T>>>) {
                return PublishedValue<void>{std::move(result->value), result->fresh_until};
            } else {
                std::shared_ptr<const T> value = std::move(*result);
                return PublishedValue<void>{std::move(value)};
            }
        }
    };

    class Awaiter {
        FetchAwaiter fetch_;
        RequestTask<detail::PublishedSnapshot> task_;

    public:
        Awaiter(std::shared_ptr<detail::PublicationState> state, Fetch&& fetch)
            : fetch_(std::move(fetch)), task_(detail::run_publication(std::move(state), fetch_)) {}
        Awaiter(const Awaiter&) = delete;
        Awaiter(Awaiter&&) = delete;
        ~Awaiter() {
            // Abandon the child before destroying task_ can wake its waiters.
            fetch_.child.reset();
        }

        bool await_ready() const noexcept { return task_.operator co_await().await_ready(); }

        template<class Promise>
        std::coroutine_handle<> await_suspend(std::coroutine_handle<Promise> parent) noexcept {
            return task_.operator co_await().await_suspend(parent);
        }

        Result<std::shared_ptr<const T>> await_resume() {
            auto result = std::move(task_).operator co_await().await_resume();
            if (!result) return unexpected(std::move(result).error());
            return std::static_pointer_cast<const T>(std::move(*result));
        }
    };

public:
    PublicationOperation(PublicationOperation&&) = default;
    auto operator co_await() && {
        return Awaiter{std::move(state_), std::move(fetch_)};
    }

private:
    template<class U, class F>
    friend PublicationOperation<U, F> ensure_published(std::shared_ptr<const Republishable<U>>, F);

    PublicationOperation(std::shared_ptr<detail::PublicationState> state, Fetch&& fetch)
        : state_(std::move(state)), fetch_(std::move(fetch)) {}
    std::shared_ptr<detail::PublicationState> state_;
    Fetch fetch_;
};

} // namespace aniparse
