#include "Operations.hpp"
#include "ShortCircuitTask.hpp"
#include <aniparse/utility/Result.hpp>
#include <stdexcept>

namespace request_task_benchmark {
namespace {
using namespace aniparse;
constexpr int leaf_value = 42;
constexpr long unavailable_status = 503;
template<class T> using LegacyTask = asyncnet::NetworkTask<Result<T>>;

RequestError make_failure() {
    return {RequestErrorCode::ServerError,
        "The upstream service is temporarily unavailable", unavailable_status,
        "A representative response body preserved through every task layer"};
}

// Keep the same exception type and payload as expected::value(), but create it
// only at the leaf. Each ordinary network promise retains an exception_ptr and
// rethrows it when the parent resumes; no Result is constructed in this chain.
asyncnet::NetworkTask<int> exception_chain(unsigned depth, bool fails) {
    if (depth == 0) {
        if (fails) throw tl::bad_expected_access<RequestError>(make_failure());
        co_return leaf_value;
    }
    co_return (co_await exception_chain(depth - 1, fails)) + 1;
}

template<template<class> class Task, bool Checked>
Task<int> chain(unsigned depth, bool fails) {
    if (depth == 0) {
        if (fails) {
            co_return unexpected(make_failure());
        }
        co_return leaf_value;
    }
    if constexpr (Checked) {
        co_return (co_await chain<Task, Checked>(depth - 1, fails)).value() + 1;
    } else {
        auto result = co_await chain<Task, Checked>(depth - 1, fails);
        if (!result) co_return unexpected(std::move(result).error());
        co_return *result + 1;
    }
}

template<bool Checked>
experiment::Task<int> short_circuit_chain(unsigned depth, bool fails) {
    if (depth == 0) {
        if (fails) co_return unexpected(make_failure());
        co_return leaf_value;
    }
    if constexpr (Checked) {
        auto value = co_await experiment::unpack(co_await short_circuit_chain<Checked>(depth - 1, fails));
        co_return value + 1;
    } else {
        auto result = co_await short_circuit_chain<Checked>(depth - 1, fails);
        if (!result) co_return unexpected(std::move(result).error());
        co_return *result + 1;
    }
}

template<template<class> class Task, bool Checked>
std::uint64_t run(unsigned depth, bool fails) {
    auto task = chain<Task, Checked>(depth, fails);
    task.start();
    if (!task.done()) throw std::logic_error("benchmark task did not complete");
    const auto& result = task.promise().result();
    if (fails) {
        if (result || result.error().code != RequestErrorCode::ServerError ||
            result.error().http_status != unavailable_status) {
            throw std::logic_error("benchmark lost request error");
        }
        return result.error().message.size() + result.error().body.size();
    }
    if (!result || *result != leaf_value + static_cast<int>(depth)) {
        throw std::logic_error("benchmark lost successful result");
    }
    return static_cast<std::uint64_t>(*result);
}
}
template<bool Checked>
std::uint64_t run_experiment(unsigned depth, bool fails) {
    auto task = short_circuit_chain<Checked>(depth, fails);
    task.start();
    const auto& result = task.result();
    if (fails) {
        if (result || result.error().code != RequestErrorCode::ServerError ||
            result.error().http_status != unavailable_status) {
            throw std::logic_error("benchmark lost request error");
        }
        return result.error().message.size() + result.error().body.size();
    }
    if (!result || *result != leaf_value + static_cast<int>(depth)) {
        throw std::logic_error("benchmark lost successful result");
    }
    return static_cast<std::uint64_t>(*result);
}
std::uint64_t short_circuit(unsigned depth, bool fails) { return run_experiment<true>(depth, fails); }
std::uint64_t experiment_manual(unsigned depth, bool fails) { return run_experiment<false>(depth, fails); }
std::uint64_t exceptions(unsigned depth, bool fails) {
    auto task = exception_chain(depth, fails);
    task.start();
    if (!task.done()) throw std::logic_error("benchmark task did not complete");
    try {
        const auto result = task.promise().result();
        if (fails || result != leaf_value + static_cast<int>(depth)) {
            throw std::logic_error("benchmark lost successful result");
        }
        return static_cast<std::uint64_t>(result);
    } catch (const tl::bad_expected_access<RequestError>& failure) {
        const auto& error = failure.error();
        if (!fails || error.code != RequestErrorCode::ServerError ||
            error.http_status != unavailable_status) {
            throw std::logic_error("benchmark lost request error");
        }
        return error.message.size() + error.body.size();
    }
}
std::uint64_t legacy(unsigned depth, bool fails) { return run<LegacyTask, false>(depth, fails); }
std::uint64_t manual(unsigned depth, bool fails) { return run<aniparse::RequestTask, false>(depth, fails); }
std::uint64_t checked(unsigned depth, bool fails) { return run<aniparse::RequestTask, true>(depth, fails); }
}
