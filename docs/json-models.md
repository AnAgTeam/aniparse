# JSON response models {#json-models}

Keep a source's wire models beside its parser. Describe only the fields it uses
with Boost.Describe and convert the response with `json::decode`.
At a request boundary, use `decode_response` to map conversion failures to
`RequestError`. Unknown members are ignored. Prefer owning strings and containers
in response models so the JSON document can be released after conversion. Shared
domain models need no JSON dependency.

```cpp
#include <aniparse/json/Decode.hpp>
#include <boost/describe.hpp>
#include <optional>
#include <string>

namespace source {
struct Author {
    std::string name;
};
BOOST_DESCRIBE_STRUCT(Author, (), (name))

struct Book {
    int id;
    std::string title;
    std::optional<std::string> next_cursor;
    aniparse::Tolerant<Author> author;
};
BOOST_DESCRIBE_STRUCT(Book, (), (id, title, next_cursor, author))
}

auto book = aniparse::json::decode<source::Book>(document);
if (!book) {
    // Map book.error().message() to UnexpectedResponse at the response boundary.
}
```

## From an HTTP response to a model

`request_json` fetches the response, checks its HTTP status and parses JSON text.
`decode_response` then converts the DOM into the source's model. Keep these steps
at the response boundary; mapping functions consume the decoded model:

```cpp
#include <aniparse/runtime/DecodeResponse.hpp>
#include <aniparse/runtime/RequestContext.hpp>

aniparse::RequestTask<source::Book> load_book(
    aniparse::RequestContext context, std::string url) {
    auto document = co_await context.request_json(
        aniparse::GetRequest{.url = std::move(url)});
    if (!document) {
        co_return aniparse::unexpected(std::move(document.error()));
    }
    co_return aniparse::decode_response<source::Book>(
        *document, "Invalid book response");
}
```

The conversion helper returns `Result<T>`. On failure it sets
`RequestErrorCode::UnexpectedResponse`, prefixes the conversion message with the
supplied description, and attaches reserialized JSON as the error body. HTTP and
JSON syntax failures come from `request_json`, which retains the raw response body.
Interpret source-specific error envelopes, such as GraphQL `errors`, before
decoding their success payload. The helper cannot infer those protocols.

Diagnostics enrich the returned error; they do not write to `Logger` or collect
an HTTP request/response history. A test session or application that needs a
complete request trace must record that context separately.

Use `json::decode<T>` directly for conversion without request-error mapping,
including pure fixture tests. Both entry points use the same default build policy.
Once conversion succeeds, validate domain constraints and map the result into
`MangaInfo`, `AnimeInfo` or another shared model.

## Choose required and optional fields

| Field | Missing or null | Invalid present value |
| --- | --- | --- |
| `T` | Error for a non-nullable required type | Error |
| `std::optional<T>` | Empty by default | Error |
| `aniparse::Tolerant<T>` | Empty by default | Empty in normal conversion; error with `json::Strict` |

For a missing described member Boost leaves its default initialization in place.
Thus an optional-like member with an explicit nonempty initializer retains that
value when absent; explicit null clears it. A required `int id = 5` still fails
when `id` is missing. Use empty initialization for optional response fields unless
the source explicitly defines a fallback.

`Tolerant<T>` is an optional value with `has_value`, `value`, `value_or`, `reset`,
dereference and arrow access. It stores no diagnostic and catches no exceptions.
Its JSON converter suppresses errors returned by the inner `try_value_to<T>`;
allocation failures are not suppressed. Custom converters should return conversion
errors deliberately. Numeric and other ordinary conversions follow Boost.JSON's
rules; this layer does not add coercions or domain validation.

Repeated names in the described C++ model are rejected at compile time, including
conflicts between inherited members. This is separate from duplicate keys in JSON
text: Boost's parser retains the last value of a repeated key before conversion
starts. Unknown JSON fields remain ignored.

Diagnostic conversion uses Boost's category selection, container insertion and
variant machinery. Public `is_*_like` specializations retain their meaning;
`boost::variant2::variant` receives the same speculative-error handling as
`std::variant`. Unsupported destination types are not enabled by diagnostics:
for example, Boost 1.91's generic conversion rejects `std::tuple<>` and
`std::array<T, 0>`. A dynamic container still accepts an empty JSON array.

## Test the same models strictly

```cpp
auto checked = aniparse::json::decode<source::Book>(
    document, aniparse::json::Strict{});
```

Strict mode propagates the original conversion error through nested models,
containers and tolerant wrappers. It still accepts absent/null optional fields.
Use fixture assertions for fields expected to be present: strict conversion alone
cannot detect a field that disappeared. Test deliberately damaged fixtures in both
modes. The policy is explicit, with no debug/release behavior switch.

Contexts are forwarded to inner conversions, including custom `tag_invoke`
converters. Combine strict mode and other Boost conversion contexts in a
`std::tuple`; their order does not change the tolerance policy.

## Select the build policy

`Strict` controls whether malformed `Tolerant` values fail conversion.
`Diagnostics` independently enables an owned error path and type details:

```cpp
auto ordinary = aniparse::json::decode<source::Book>(document, nullptr);
auto strict = aniparse::json::decode<source::Book>(document, aniparse::json::Strict{});
auto detailed = aniparse::json::decode<source::Book>(document, aniparse::json::Diagnostics{});
auto checked = aniparse::json::decode<source::Book>(document,
    std::tuple{aniparse::json::Strict{}, aniparse::json::Diagnostics{}});
```

Without `Diagnostics`, the result is `Result<T, boost::system::error_code>` and
conversion uses ordinary Boost without instantiating the diagnostic traversal.
With `Diagnostics`, the error type is `json::DecodeError`. Both errors provide
`message()`, so parser error mapping can use the same code in either mode.

Calls without an explicit context use `json::DefaultContext`. Two independent
CMake options select its policy:

| Option | Default | Effect |
| --- | --- | --- |
| `ANIPARSE_JSON_DIAGNOSTICS` | `ON` | Include the failing path and type details in conversion errors |
| `ANIPARSE_JSON_STRICT` | `OFF` for library builds; `ON` for fresh test builds | Reject malformed `Tolerant` values |

Production builds therefore diagnose required failures while retaining tolerance
for optional metadata. Core, parser and extension test builds default to
`Strict + Diagnostics`. Both options are independent of Debug/Release. Explicit
cache settings take precedence: configure tests with `-DANIPARSE_JSON_STRICT=OFF`
to check production tolerance, or turn diagnostics off independently to check the
plain Boost error channel. Turning both off selects ordinary tolerant conversion
without instantiating diagnostic traversal.

Test defaults are selected before configuring the core. In a composition build,
set the options at the top level before adding the core or any parser library.
CMake retains cached choices when test options change; set the desired policy
explicitly or use a fresh build directory. The core target publishes both
definitions to its CMake consumers, so parser libraries and test executables use
the same policy. Installed CMake targets retain their build's settings. Consumers
outside CMake must use the definitions of their prebuilt library; without either
definition, the headers select the production defaults.

Defining macros only on a test executable cannot change a precompiled parser.
Rebuild the core, parser libraries and consumers with the selected CMake options;
do not override definitions separately on individual targets. This policy only
affects calls through `json::decode`, including parser response helpers that use
`DefaultContext`. Direct Boost conversion and manual field access keep their
existing behavior.

An explicit context replaces the default. Use `json::Diagnostics{}` for production
behavior, or `nullptr` for tolerant conversion without diagnostics, in a checked
build. Compose `json::DefaultContext{}` into a context
tuple alongside a custom converter's settings to preserve the build policy.

## Choose the unit of loss

```cpp
aniparse::Tolerant<std::vector<Author>> authors; // an error drops the whole list
std::vector<aniparse::Tolerant<Author>> credits; // an error empties one slot
```

The second form preserves the input length and ordering; it does not automatically
filter empty entries. Filter them explicitly when appropriate:

```cpp
auto names = credits
    | std::views::filter([](const auto& credit) { return credit.has_value(); })
    | std::views::transform([](const auto& credit) -> const std::string& {
        return credit->name;
    });
```

This range borrows the decoded model. The model itself owns its data. Required
identities, pagination and content used for reading/playback should not silently
disappear. An empty required array is valid; a missing or malformed one is not.
Perform source-specific validation, such as supported media kinds and positive
IDs, after structural conversion.

With C++23 library support, materialize a range explicitly when it must outlive
the model: `names | std::ranges::to<std::vector<std::string>>()`. In C++20, copy
its elements into an owning container. A lazy range does not extend model lifetime.

## Custom representations

Use standard vectors, maps, arrays and tuples for ordinary JSON structures. Add
a small `tag_invoke` converter when a source uses a different scalar encoding or
when a value needs a custom representation. Put it in the destination type's
namespace so Boost finds it through argument-dependent lookup.

For example, an author list can be converted directly to owned names. The
four-argument overload receives both the selected context and the full context;
forward the latter when converting nested models:

```cpp
#include <vector>

namespace source {
struct AuthorNames {
    std::vector<std::string> values;
};

template<class Context, class FullContext>
boost::system::result<AuthorNames> tag_invoke(
    boost::json::try_value_to_tag<AuthorNames>, const boost::json::value& input,
    const Context&, const FullContext& context) {
    auto authors = boost::json::try_value_to<std::vector<Author>>(input, context);
    if (!authors) {
        return {boost::system::in_place_error, authors.error()};
    }
    AuthorNames names;
    names.values.reserve(authors->size());
    for (auto& author : *authors) {
        names.values.push_back(std::move(author.name));
    }
    return names;
}
}
```

Forwarding preserves `Strict`, diagnostics and any source-specific settings.
Starting a new `json::decode` inside the converter would start a separate
diagnostic traversal; converting without the full context would lose the caller's
policy. Return conversion errors instead of default values so a surrounding
`Tolerant<AuthorNames>` can decide whether to suppress the failure.

## Conversion diagnostics

With `json::Diagnostics`, `json::decode<T>` returns `Result<T, json::DecodeError>`.
Its error owns the JSON
path, expected and actual types, and the original Boost error code. The error
remains valid after the input document and conversion stack are destroyed.
Examples of `error().message()`:

```text
$.authors[1].name: expected string, got integer (value is not a string)
$.id: required field is missing (expected signed integer)
$[2]: expected signed integer, got null (not a number)
```

The path starts at `$`. Described fields and ordinary map keys use `.name`;
other keys use a JSON-escaped string, such as `$["author.name"]`. All sequential
containers, including pairs and tuples, use `[index]`. A wrong container size is
reported at the container itself. The first failed required conversion wins;
described fields are visited in their declaration order.

Traversal borrows a linked chain of stack nodes. No path string is assembled on
successful conversion. Built-in scalar leaves create a path node only on failure.
Discarded `Tolerant` failures and rejected variant-like alternatives do not
allocate diagnostics either. If all variant alternatives fail, the error names
the variant's JSON node; it does not collect errors from every alternative.
Allocations needed by the destination model still occur normally.

Existing custom `tag_invoke` converters retain precedence. Their errors are
located at the current conversion boundary. Forwarding the full context into
nested model/container conversions enables diagnostics for those traversals;
manual `object.at(...)` access inside a custom converter cannot automatically
add field names to the path. A converter that speculatively tries alternatives
should keep those probes opaque rather than forwarding diagnostics to them.

String views still borrow the input document; `decode` does not extend its
lifetime. Decode container storage first and derive ranges/spans from that
storage. Destination containers must own their storage.

The simpler `boost::json::try_value_to<T>` entry point remains available through
`json/Conversion.hpp` when only a Boost error code is needed. Both entry points
support the same `Strict` policy.

The implementation uses internal Boost traversal helpers because the public API
does not expose element-visiting hooks. Differential runtime and compile-failure
tests guard this integration when updating Boost. The explicit requirement that
destination containers own their storage still applies.

## Diagnose only after failure

For diagnostics only after a failed ordinary conversion, call `decode_error<T>`
in the error branch with the same parsed JSON and conversion context:

```cpp
auto book = boost::json::try_value_to<source::Book>(document, context);
if (!book) {
    auto error = aniparse::json::decode_error<source::Book>(document, context);
    // Map error.message() to UnexpectedResponse at the response boundary.
}
```

The successful path does not receive a diagnostic context. A failure repeats
model conversion to recover the path; it does not parse the JSON text again.
Custom converters must be repeatable. `decode_error` throws `std::logic_error`
if the second pass succeeds: no failure can be reported for that input/context.
Use the single-pass `decode` when converters cannot safely run twice.

## Benchmark

Enable `ANIPARSE_BUILD_BENCHMARKS` and build `json-decode-benchmark` in Release
mode. It compares `boost::json::try_value_to`, `json::decode`, and ordinary Boost
with `json::decode_error` in its error branch on the same
pre-parsed inputs and models. The CSV output reports median nanoseconds per
conversion, their ratio, and C++ allocation counts. JSON text parsing and error
message formatting are outside the timed region; creating an owned diagnostic
on failure is included. Separate translation units and an observable result
prevent the driver from discarding model construction.

Each case uses nine samples in rotating order after calibration. Successful
cases fail the benchmark if diagnostics add C++ allocations. The counter covers
`operator new` calls, including aligned allocation, but not direct `malloc` calls
inside dependencies. Cases include a homogeneous fixed array, nested response
pages, tuples, ignored tolerant failures, variant retries, and fatal errors.

## Dynamic JSON

Use the Boost.JSON DOM directly when a dynamic structure needs a custom traversal,
such as rendering rich text without building an intermediate tree. Check fields
with `if_contains`, inspect types with `if_object`, `if_array` or `if_string`, and
iterate Boost containers with ordinary loops or standard ranges. DOM pointers and
references borrow the document; keep it alive throughout the traversal.

JavaScript literal extraction through `html::parse_json_var` or
`html::parse_json_call_argument` is a separate step; decode the resulting DOM
with the same model API. Outgoing JSON may still be built with Boost objects and
arrays. A separate request model with `boost::json::value_from` is useful when
its shape is reused; response models do not prescribe request serialization.
