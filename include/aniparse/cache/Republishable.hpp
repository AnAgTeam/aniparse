/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/detail/PublishedFlight.hpp"

#include <memory>
#include <utility>

namespace aniparse {

template<class T, class Fetch> class PublicationOperation;

/**
 * @brief A shared cache cell serving its fresh immutable snapshot or its seed.
 *
 * The snapshot and its deadline are published together under the cell mutex.
 * A plain shared pointer remains fresh until replacement or eviction.
 *
 * Concurrent ensure_published calls share one in-flight fetch and its outcome.
 * A failed attempt leaves the cell cold; a later call can start a new attempt.
 * Direct publish remains an independent snapshot replacement.
 *
 * @tparam T Payload type; snapshots are shared as `std::shared_ptr<const T>`.
 *
 * @code
 * // Empty seed: snapshot() is null until warmed; fetch gates on is_fetched().
 * auto v = ctx.resources().get<Republishable<std::string>>();
 *
 * // Seeded: snapshot() returns the seed until the first publish. A seed needs a
 * // build argument, so use the factory overload of get:
 * auto c = ctx.resources().get<Republishable<SourceOverrides>>(
 *     [] { return Republishable<SourceOverrides>{make_seed()}; });
 * @endcode
 *
 * @note Thread safe. Concurrent @ref publish / @ref snapshot are safe (the cell's
 *       store/load are mutex-guarded); a reader holds the returned `shared_ptr`,
 *       so a concurrent publish cannot free the snapshot it is reading. Keep the
 *       enclosing cache handle alive for the whole read so a concurrent
 *       evict/clear cannot free the object. Swaps are rare (warm/refresh), so the
 *       cell's lock is not a hot path.
 */
template <class T>
class Republishable {
public:
	Republishable() = default;

	/// Construct with the value @ref snapshot serves until the first @ref publish.
	explicit Republishable(std::shared_ptr<const T> seed) : seed_(std::move(seed)) {}

	/// Only moved while installing an unshared temporary into the resource cache.
	Republishable(Republishable&& other) noexcept
	    : seed_(std::move(other.seed_)), state_(std::move(other.state_.snapshot)) {}

	/// Factory for the no-argument `ResourceCache::get`: an empty seed. Seeded
	/// values are built through the factory overload of `get` (see the class docs).
	static Republishable make() { return Republishable{}; }

	/// The fresh snapshot, or the seed when cold or expired.
	[[nodiscard]] std::shared_ptr<const T> snapshot() const {
		std::lock_guard lock(state_.mutex);
		return state_.snapshot.fresh() ? std::static_pointer_cast<const T>(state_.snapshot.value) : seed_;
	}

	/// True while a published snapshot is fresh.
	[[nodiscard]] bool is_fetched() const {
		std::lock_guard lock(state_.mutex);
		return state_.snapshot.fresh();
	}

	/// Publish a snapshot with unlimited freshness.
	void publish(std::shared_ptr<const T> value) const {
		std::lock_guard lock(state_.mutex);
		state_.snapshot = {std::move(value)};
	}

private:
    template <class U, class Fetch>
    friend PublicationOperation<U, Fetch>
    ensure_published(std::shared_ptr<const Republishable<U>> cell, Fetch fetch);

	/// Immutable after construction: served before the first publish. A plain
	/// member (not a cell) — never written once built, so concurrent reads are safe.
	std::shared_ptr<const T> seed_;

	/// The published snapshot; null until the first @ref publish. `mutable` so
	/// @ref publish can store through the const cache handle (logical constness).
	mutable detail::PublicationState state_;
};

} // namespace aniparse
