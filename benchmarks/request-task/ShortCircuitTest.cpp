#include "ShortCircuitTask.hpp"
#include "../../tests/catch_amalgamated.hpp"
#include <memory>
#include <vector>

using namespace aniparse;
namespace ex = request_task_benchmark::experiment;
namespace {
RequestError failure() {
    return {RequestErrorCode::RateLimited, "Retry later", 429, "response body"};
}
struct Probe {
    std::vector<int>& log;
    int id;
    ~Probe() { log.push_back(id); }
};
ex::Task<int> leaf(bool fails) {
    if (fails) co_return unexpected(failure());
    co_return 41;
}
ex::Task<int> chain(int depth, std::vector<int>& destroyed, bool& continued) {
    Probe probe{destroyed, depth};
    if (depth == 0) {
        co_return co_await ex::unpack(Result<int>(unexpected(failure())));
    }
    auto value = co_await ex::unpack(co_await chain(depth - 1, destroyed, continued));
    continued = true;
    co_return value;
}
}

TEST_CASE("unpack destroys every failed frame before returning to the consumer") {
    std::vector<int> destroyed;
    bool continued = false;
    auto task = chain(4, destroyed, continued);
    task.start();
    REQUIRE(task.done());
    REQUIRE_FALSE(task.result());
    CHECK(task.result().error().code == RequestErrorCode::RateLimited);
    CHECK(task.result().error().message == "Retry later");
    CHECK(task.result().error().http_status == 429);
    CHECK(task.result().error().body == "response body");
    CHECK(destroyed == std::vector<int>{0, 1, 2, 3, 4});
    CHECK_FALSE(continued);
    task.start(); // Completion must not accidentally resume the discarded frame.
    CHECK(destroyed.size() == 5);
}

TEST_CASE("unpack cleans up an lvalue task before its parent continues") {
    std::vector<int> destroyed;
    bool continued = false;
    auto child = chain(1, destroyed, continued);
    auto consumer = [&]() -> RequestTask<int> {
        const auto& result = co_await child;
        CHECK(destroyed == std::vector<int>{0, 1});
        REQUIRE_FALSE(result);
        co_return 42;
    };
    auto parent = consumer();
    parent.start();
    REQUIRE(parent.done());
    CHECK(parent.promise().result().value() == 42);
    CHECK_FALSE(child.result()); // Result survives frame destruction and remains readable.
}

TEST_CASE("unpack success and explicit recovery remain available") {
    auto consumer = []() -> ex::Task<int> {
        auto result = co_await leaf(true);
        REQUIRE_FALSE(result);
        auto value = co_await ex::unpack(co_await leaf(false));
        co_return value + 1;
    };
    auto task = consumer();
    task.start();
    CHECK(task.result().value() == 42);
}

TEST_CASE("unpack works with move-only values and void") {
    auto owned = []() -> ex::Task<std::unique_ptr<int>> {
        auto value = co_await ex::unpack(Result<std::unique_ptr<int>>(std::make_unique<int>(42)));
        co_return std::move(value);
    };
    auto task = owned();
    task.start();
    REQUIRE(task.result());
    CHECK(**task.result() == 42);
    auto empty = [](bool fails) -> ex::Task<void> {
        Result<void> result;
        if (fails) result = unexpected(failure());
        co_await ex::unpack(std::move(result));
        co_return Result<void>{};
    };
    auto success = empty(false);
    success.start();
    CHECK(success.result());
    auto error = empty(true);
    error.start();
    CHECK_FALSE(error.result());
}

TEST_CASE("unpack propagates after an actual suspension") {
    std::vector<int> destroyed;
    auto suspended = [&]() -> ex::Task<int> {
        Probe probe{destroyed, 1};
        co_await std::suspend_always{};
        co_return co_await ex::unpack(Result<int>(unexpected(failure())));
    };
    auto child = suspended();
    auto consumer = [&]() -> ex::Task<int> {
        Probe probe{destroyed, 2};
        co_return co_await ex::unpack(co_await child);
    };
    auto parent = consumer();
    parent.start();
    CHECK_FALSE(parent.done());
    CHECK(destroyed.empty());
    child.start();
    REQUIRE(parent.done());
    CHECK_FALSE(parent.result());
    CHECK(destroyed == std::vector<int>{1, 2});
}

TEST_CASE("destroying an unfinished experiment task cleans up its suspended child") {
    std::vector<int> destroyed;
    auto suspended = [&]() -> ex::Task<int> {
        Probe probe{destroyed, 1};
        co_await std::suspend_always{};
        co_return 1;
    };
    auto consumer = [&]() -> ex::Task<int> {
        Probe probe{destroyed, 2};
        co_return co_await ex::unpack(co_await suspended());
    };
    {
        auto task = consumer();
        task.start();
        CHECK_FALSE(task.done());
    }
    CHECK(destroyed == std::vector<int>{1, 2});
}

TEST_CASE("unpack is not intercepted by catch but unrelated exceptions remain exceptions") {
    bool caught = false;
    auto consumer = [&]() -> ex::Task<int> {
        try {
            co_return co_await ex::unpack(co_await leaf(true));
        } catch (...) {
            caught = true;
            co_return 0;
        }
    };
    auto task = consumer();
    task.start();
    CHECK_FALSE(task.result());
    CHECK_FALSE(caught);
    auto throwing = []() -> ex::Task<int> {
        throw std::runtime_error("unexpected");
        co_return 0;
    };
    auto other = throwing();
    other.start();
    CHECK(other.done());
    CHECK_THROWS_AS(other.result(), std::runtime_error);
}

TEST_CASE("experiment task preserves network cancellation for awaited RequestTasks") {
    auto observe = []() -> RequestTask<bool> {
        co_return (co_await asyncnet::awaitables::get_stop_token).stop_requested();
    };
    auto consumer = [&]() -> ex::Task<bool> {
        co_return co_await ex::unpack(co_await observe());
    };
    auto task = consumer();
    CHECK(task.request_stop());
    auto moved = std::move(task);
    moved.start();
    CHECK(moved.result().value());
}
