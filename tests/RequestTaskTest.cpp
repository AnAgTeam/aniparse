#include "CoroTest.hpp"
#include <aniparse/utility/Result.hpp>
#include <aniparse/utility/Coroutines.hpp>
#include <memory>
#include <stdexcept>

using namespace aniparse;

namespace {
constexpr long throttled_status = 429;
RequestError failure() {
    return {RequestErrorCode::RateLimited, "Please retry later", throttled_status,
            R"({"retry_after":30})"};
}
void check_failure(const RequestError& error) {
    CHECK(error.code == RequestErrorCode::RateLimited);
    CHECK(error.message == failure().message);
    CHECK(error.http_status == throttled_status);
    CHECK(error.body == failure().body);
}
RequestTask<int> leaf(bool fails) {
    if (fails) co_return unexpected(failure());
    co_return 41;
}
RequestTask<int> propagate(int depth, bool fails) {
    if (depth == 0) co_return co_await leaf(fails);
    co_return (co_await propagate(depth - 1, fails)).value() + 1;
}
struct DestructionProbe {
    int& count;
    ~DestructionProbe() { ++count; }
};
RequestTask<int> unwind(int& destroyed, bool& continued) {
    DestructionProbe probe{destroyed};
    auto value = (co_await leaf(true)).value();
    continued = true;
    co_return value;
}
RequestTask<int> unexpected_exception() {
    throw std::logic_error("programming error");
    co_return 0;
}
RequestTask<int> wrong_error_type() {
    co_return Result<int, std::string>(unexpected(std::string("other error"))).value();
}
RequestTask<bool> observe_context() {
    auto& promise = co_await asyncnet::detail::get_promise;
    promise.set_read_bytes(7);
    promise.set_total_bytes(11);
    co_return (co_await asyncnet::awaitables::get_stop_token).stop_requested();
}
RequestTask<bool> forward_context() {
    co_return (co_await observe_context()).value();
}
RequestTask<bool> cancel_branch() {
    (co_await asyncnet::awaitables::get_stop_source).request_stop();
    co_return (co_await observe_context()).value();
}
}

CORO_TEST_CASE("RequestTask value propagates complete errors through nested tasks", "[request-task]") {
    auto success = co_await propagate(4, false);
    REQUIRE(success);
    CHECK(*success == 45);
    auto error = co_await propagate(4, true);
    REQUIRE_FALSE(error);
    check_failure(error.error());
}

CORO_TEST_CASE("RequestTask unwinds locals and skips code after failed value", "[request-task]") {
    int destroyed = 0;
    bool continued = false;
    auto result = co_await unwind(destroyed, continued);
    REQUIRE_FALSE(result);
    check_failure(result.error());
    CHECK(destroyed == 1);
    CHECK_FALSE(continued);
}

CORO_TEST_CASE("RequestTask keeps explicit recovery and local catches", "[request-task]") {
    auto manual = []() -> RequestTask<int> {
        auto result = co_await leaf(true);
        if (!result) co_return 42;
        co_return *result;
    };
    auto caught = []() -> RequestTask<int> {
        try {
            co_return (co_await leaf(true)).value();
        } catch (const tl::bad_expected_access<RequestError>& error) {
            check_failure(error.error());
            co_return 43;
        }
    };
    CHECK((co_await manual()).value() == 42);
    CHECK((co_await caught()).value() == 43);
}

CORO_TEST_CASE("RequestTask preserves unrelated exceptions", "[request-task]") {
    auto task = unexpected_exception();
    task.start();
    REQUIRE(task.done());
    CHECK_THROWS_AS(task.promise().result(), std::logic_error);
    auto other = wrong_error_type();
    other.start();
    CHECK_THROWS_AS(other.promise().result(), tl::bad_expected_access<std::string>);
    auto forward = []() -> RequestTask<int> {
        co_return (co_await unexpected_exception()).value();
    };
    auto nested = forward();
    nested.start();
    CHECK_THROWS_AS(nested.promise().result(), std::logic_error);
    co_return;
}

CORO_TEST_CASE("RequestTask value supports move-only values and void results", "[request-task]") {
    auto owned = []() -> RequestTask<std::unique_ptr<int>> {
        co_return std::make_unique<int>(42);
    };
    auto forward = [&]() -> RequestTask<int> {
        auto value = (co_await owned()).value();
        co_return *value;
    };
    CHECK((co_await forward()).value() == 42);
    auto empty = [](bool fails) -> RequestTask<void> {
        if (fails) co_return unexpected(failure());
        co_return Result<void>{};
    };
    auto forward_empty = [&](bool fails) -> RequestTask<void> {
        auto result = co_await empty(fails);
        if (!result) co_return unexpected(std::move(result).error());
        co_return Result<void>{};
    };
    CHECK((co_await forward_empty(false)).has_value());
    auto error = co_await forward_empty(true);
    REQUIRE_FALSE(error);
    check_failure(error.error());
}

CORO_TEST_CASE("RequestTask value on an lvalue preserves the original error", "[request-task]") {
    auto task = leaf(true);
    auto consumer = [&]() -> RequestTask<int> {
        const auto& result = co_await task;
        co_return result.value();
    };
    auto result = co_await consumer();
    REQUIRE_FALSE(result);
    check_failure(result.error());
    check_failure(task.promise().result().error());
}

TEST_CASE("RequestTask keeps cancellation and progress connection", "[request-task]") {
    auto task = forward_context();
    task.request_stop();
    task.start();
    REQUIRE(task.done());
    CHECK(task.promise().result().value());
    CHECK(task.read_bytes() == 7);
    CHECK(task.total_bytes() == 11);
}

TEST_CASE("RequestTask cancellation stays within a child branch", "[request-task]") {
    auto parent = []() -> RequestTask<bool> {
        auto [branch, sibling] = co_await gather(cancel_branch(), observe_context());
        CHECK(branch.value());
        CHECK_FALSE(sibling.value());
        co_return (co_await asyncnet::awaitables::get_stop_token).stop_requested();
    };
    auto task = parent();
    task.start();
    REQUIRE(task.done());
    CHECK_FALSE(task.promise().result().value());
    CHECK_FALSE(task.get_stop_source().stop_requested());
}

CORO_TEST_CASE("RequestTask cooperates with gather and generic network tasks", "[request-task]") {
    auto gathered = []() -> RequestTask<int> {
        auto [success, error] = co_await gather(leaf(false), propagate(2, true));
        CHECK(success.value() == 41);
        co_return error.value();
    };
    auto error = co_await gathered();
    REQUIRE_FALSE(error);
    check_failure(error.error());
    auto generic = []() -> asyncnet::NetworkTask<Result<int>> {
        co_return co_await leaf(false);
    };
    auto consumer = [&]() -> RequestTask<int> {
        co_return (co_await generic()).value();
    };
    CHECK((co_await consumer()).value() == 41);
}

TEST_CASE("RequestTask cleanup also works when destroyed while suspended", "[request-task]") {
    int destroyed = 0;
    auto suspended = [&]() -> RequestTask<int> {
        DestructionProbe probe{destroyed};
        co_await std::suspend_always{};
        co_return 1;
    };
    {
        auto task = suspended();
        task.start();
        CHECK_FALSE(task.done());
        CHECK(destroyed == 0);
    }
    CHECK(destroyed == 1);
}
