#pragma once
#include <aniparse/utility/Result.hpp>
#include <memory>
#include <optional>

namespace request_task_benchmark::experiment {

// Benchmark-only, single-consumer task. Not an asyncnet replacement: no gather
// integration, concurrent observers or published raw coroutine handles.
// The extra allocation keeps the result alive after an early frame destruction.
template<class T>
class Task {
public:
    struct promise_type;
    using Handle = std::coroutine_handle<promise_type>;

private:
    struct State {
        Handle handle{};
        std::optional<aniparse::Result<T>> result;
        std::exception_ptr exception;
        bool complete = false;
        ~State() { if (handle) handle.destroy(); }
    };
    std::unique_ptr<State> state_;
    explicit Task(std::unique_ptr<State> state) noexcept : state_(std::move(state)) {}

public:
    struct promise_type : asyncnet::NetworkPromise<aniparse::Result<T>> {
        State* state = nullptr;
        Task get_return_object() {
            auto owned = std::make_unique<State>();
            owned->handle = Handle::from_promise(*this);
            state = owned.get();
            return Task(std::move(owned));
        }
        template<class U>
        void return_value(U&& value) {
            state->result.emplace(std::forward<U>(value));
        }
        void unhandled_exception() noexcept {
            state->exception = std::current_exception();
        }
        auto final_suspend() noexcept {
            struct Final {
                bool await_ready() const noexcept { return false; }
                std::coroutine_handle<> await_suspend(Handle handle) noexcept {
                    auto& promise = handle.promise();
                    promise.disconnect_stop();
                    promise.state->complete = true;
                    const auto completion = promise.completion_;
                    return completion.notify(completion.context);
                }
                void await_resume() noexcept {}
            };
            return Final{};
        }
        std::coroutine_handle<> abort(Handle handle, aniparse::RequestError error) {
            // Everything that can throw happens before destroying the suspended
            // frame. If storing fails, normal unhandled_exception handles it.
            state->result.emplace(aniparse::unexpected(std::move(error)));
            const auto completion = this->completion_;
            state->handle = nullptr; // Disarm the owner's later destroy().
            state->complete = true;
            handle.destroy(); // Also destroys this promise and the unpack awaiter.
            // No access to this, state, handle, or awaiter after destruction.
            return completion.notify(completion.context);
        }
    };

    Task(Task&&) noexcept = default;
    Task& operator=(Task&&) noexcept = default;
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;

    bool done() const noexcept { return state_->complete; }
    void start() {
        if (!done()) state_->handle.resume();
    }
    bool request_stop() {
        return !done() && state_->handle.promise().request_stop();
    }
    const aniparse::Result<T>& result() const {
        if (!done()) throw std::logic_error("experiment task is not complete");
        if (state_->exception) std::rethrow_exception(state_->exception);
        return *state_->result;
    }

    template<bool Move>
    struct Awaiter {
        State* state;
        bool await_ready() const noexcept { return state->complete; }
        template<class P>
        std::coroutine_handle<> await_suspend(std::coroutine_handle<P> parent) {
            auto& promise = state->handle.promise();
            if constexpr (asyncnet::concepts::derived_from_template<P, asyncnet::NetworkPromise>) {
                promise.connect_with(parent.promise().await_transform(
                    asyncnet::detail::GetSelfTag{}).await_resume());
            }
            promise.continuation(parent);
            return state->handle;
        }
        decltype(auto) await_resume() const {
            if (state->exception) std::rethrow_exception(state->exception);
            if constexpr (Move) return std::move(*state->result);
            else return std::as_const(*state->result);
        }
    };
    auto operator co_await() const& noexcept { return Awaiter<false>{state_.get()}; }
    auto operator co_await() && noexcept { return Awaiter<true>{state_.get()}; }
};

template<class T>
struct Unpack {
    aniparse::Result<T> result;
    bool await_ready() const noexcept { return result.has_value(); }
    template<class P>
        requires requires(P& promise, std::coroutine_handle<P> handle, aniparse::RequestError error) {
            promise.abort(handle, std::move(error));
        }
    std::coroutine_handle<> await_suspend(std::coroutine_handle<P> handle) {
        // abort destroys this awaiter. Do not access members afterwards.
        return handle.promise().abort(handle, std::move(result).error());
    }
    T await_resume() {
        if constexpr (!std::is_void_v<T>) return std::move(*result);
    }
};

template<class T>
auto unpack(aniparse::Result<T> result) {
    return Unpack<T>{std::move(result)};
}
} // namespace request_task_benchmark::experiment
