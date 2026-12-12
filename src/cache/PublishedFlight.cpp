/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/detail/PublishedFlight.hpp"

#include <utility>

namespace aniparse::detail {

PublishedFlightBase::Waiter::Waiter(std::shared_ptr<PublishedFlightBase> flight)
    : flight_(std::move(flight)) {}

PublishedFlightBase::Waiter::~Waiter() {
    std::lock_guard lock(flight_->mutex_);
    if (queued_) flight_->waiters_.erase(position_);
}

bool PublishedFlightBase::Waiter::await_ready() const noexcept { return false; }

bool PublishedFlightBase::Waiter::await_suspend(std::coroutine_handle<> continuation) {
    std::lock_guard lock(flight_->mutex_);
    if (flight_->completed_) return false;
    continuation_ = continuation;
    position_ = flight_->waiters_.insert(flight_->waiters_.end(), this);
    queued_ = true;
    return true;
}

void PublishedFlightBase::Waiter::await_resume() const noexcept {}

void PublishedFlightBase::complete() noexcept {
    std::unique_lock lock(mutex_);
    completed_ = true;
    // Pop individually: a resumed caller may destroy another waiting task.
    // Never hold the state lock while executing arbitrary continuations.
    while (!waiters_.empty()) {
        auto* waiter = waiters_.front();
        waiters_.pop_front();
        waiter->queued_ = false;
        auto continuation = waiter->continuation_;
        lock.unlock();
        continuation.resume();
        lock.lock();
    }
}

PublicationAttempt::PublicationAttempt(PublicationState& state) : state_(state) {
    std::lock_guard lock(state_.mutex);
    if (state_.snapshot.fresh()) {
        cached_ = state_.snapshot.value;
        return;
    }
    if (!state_.flight) {
        state_.flight = std::make_shared<PublishedFlight>();
        leader_ = true;
    }
    flight_ = state_.flight;
}

PublicationAttempt::~PublicationAttempt() {
    if (leader_) finish();
}

void PublicationAttempt::finish() noexcept {
    {
        std::lock_guard lock(state_.mutex);
        state_.flight.reset();
    }
    leader_ = false;
    flight_->complete();
}

void PublicationAttempt::publish(Result<PublishedValue<void>> result, bool cancelled) {
    if (cancelled) {
        flight_->outcome = make_request_error(RequestErrorCode::Cancelled, "Cache load cancelled");
    } else if (!result) {
        flight_->outcome = unexpected(std::move(result).error());
    } else {
        flight_->outcome = result->value;
        std::lock_guard lock(state_.mutex);
        state_.snapshot = result->fresh() ? std::move(*result) : PublishedValue<void>{};
    }
    finish();
}

void PublicationAttempt::fail(std::exception_ptr exception) noexcept {
    flight_->exception = std::move(exception);
    finish();
}

Result<PublishedSnapshot> PublicationAttempt::result(bool cancelled) const {
    if (cancelled) return make_request_error(RequestErrorCode::Cancelled, "Cache load cancelled");
    if (flight_->exception) std::rethrow_exception(flight_->exception);
    return flight_->outcome;
}

RequestTask<PublishedSnapshot> run_publication(std::shared_ptr<PublicationState> state,
                                               PublicationFetch& fetch) {
    auto stop = co_await asyncnet::awaitables::get_stop_token;
    if (stop.stop_requested()) {
        co_return make_request_error(RequestErrorCode::Cancelled, "Cache load cancelled");
    }

    PublicationAttempt attempt(*state);
    if (auto cached = attempt.take_cached()) co_return cached;
    if (attempt.is_leader()) {
        try {
            auto built = co_await fetch;
            attempt.publish(std::move(built), stop.stop_requested());
        } catch (...) {
            attempt.fail(std::current_exception());
        }
    } else {
        co_await attempt.waiter();
    }
    co_return attempt.result(stop.stop_requested());
}

} // namespace aniparse::detail
