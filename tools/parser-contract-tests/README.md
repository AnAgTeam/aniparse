# Parser contract runner

Load the core with `add_subdirectory` or `find_package(aniparse CONFIG REQUIRED)`
before registering test providers. A provider names a CMake library target and
a C++ function taking `ParserStore&` and `std::vector<contract_tests::Sample>&`.
The function registers the library's parsers and can add default inputs for them.

```cmake
aniparse_contract_provider(my_parser_library
    HEADER "${CMAKE_CURRENT_SOURCE_DIR}/tests/ContractSources.hpp"
    FUNCTION "my_parsers::register_contract_sources"
    SOURCES "tests/ContractSources.cpp"
)

add_aniparse_contract_runner(parser-live
    PROVIDERS my_parser_library another_parser_library third_parser_library
)
```

All named libraries need provider metadata. The runner links them and compiles
a registry with one explicit call per provider. Optional `SOURCES` are compiled
into the runner, so test data can stay outside the production library. If the
registrar is already in the library, omit `SOURCES`.

Build `parser-live` explicitly. Run it with `--list-sources` or select a parser
using `--parser <id>`, optionally `--catalog <id>`, and a Catch2 test filter.
