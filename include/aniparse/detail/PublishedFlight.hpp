/*
 * Copyright (C) 2026 Toilettrauma
 */
#pragma once
#include "aniparse/utility/Result.hpp"
#include "aniparse/cache/PublishedValue.hpp"

#include <coroutine>
#include <exception>
#include <list>
#include <memory>
#include <mutex>
#include <utility>

namespace aniparse::detail {

// Synchronization independent of the published payload. A suspended waiter
// unregisters when destroyed. Task owners must still serialize destruction
// against execution/resumption of that same task.
class PublishedFlightBase {
public:
    class Waiter {
    public:
        explicit Waiter(std::shared_ptr<PublishedFlightBase> flight);
        Waiter(const Waiter&) = delete;
        Waiter(Waiter&&) = delete;
        ~Waiter();

        bool await_ready() const noexcept;
        bool await_suspend(std::coroutine_handle<> continuation);
        void await_resume() const noexcept;

    private:
        friend class PublishedFlightBase;
        std::shared_ptr<PublishedFlightBase> flight_;
        std::coroutine_handle<> continuation_;
        std::list<Waiter*>::iterator position_;
        bool queued_ = false;
    };

    void complete() noexcept;

protected:
    PublishedFlightBase() = default;
    ~PublishedFlightBase() = default;

private:
    std::mutex mutex_;
    bool completed_ = false;
    std::list<Waiter*> waiters_;
};

using PublishedSnapshot = std::shared_ptr<const void>;

struct PublishedFlight : PublishedFlightBase {
    Result<PublishedSnapshot> outcome = make_request_error(RequestErrorCode::Cancelled, "Cache load abandoned");
    std::exception_ptr exception;
};

// Each cell is reached exclusively through its typed Republishable<T>.
struct PublicationState {
    PublicationState() = default;
    explicit PublicationState(PublishedValue<void> current) : snapshot(std::move(current)) {}

    PublishedValue<void> snapshot; // Guarded by mutex together with flight.
    std::mutex mutex;
    std::shared_ptr<PublishedFlight> flight;
};

// Type-erase the awaiter, preserving the original typed fetch coroutine.
class PublicationFetch {
public:
    using Parent = RequestTask<PublishedSnapshot>::coroutine_handle;
    virtual ~PublicationFetch() = default;
    virtual bool await_ready() = 0;
    virtual std::coroutine_handle<> await_suspend(Parent parent) noexcept = 0;
    virtual Result<PublishedValue<void>> await_resume() = 0;
};

RequestTask<PublishedSnapshot> run_publication(std::shared_ptr<PublicationState> state,
                                               PublicationFetch& fetch);

class PublicationAttempt {
public:
    explicit PublicationAttempt(PublicationState& state);
    PublicationAttempt(const PublicationAttempt&) = delete;
    ~PublicationAttempt();

    bool is_leader() const noexcept { return leader_; }
    PublishedSnapshot take_cached() noexcept { return std::move(cached_); }
    PublishedFlight::Waiter waiter() const { return PublishedFlight::Waiter{flight_}; }
    void publish(Result<PublishedValue<void>> result, bool cancelled);
    void fail(std::exception_ptr exception) noexcept;
    Result<PublishedSnapshot> result(bool cancelled) const;

private:
    void finish() noexcept;
    PublicationState& state_;
    PublishedSnapshot cached_;
    std::shared_ptr<PublishedFlight> flight_;
    bool leader_ = false;
};

} // namespace aniparse::detail
