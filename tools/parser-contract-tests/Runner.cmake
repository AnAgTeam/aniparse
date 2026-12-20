include_guard(GLOBAL)

# Attach test inputs to a provider without adding test sources to its library.
function(aniparse_contract_provider target)
    cmake_parse_arguments(PARSE_ARGV 1 PROVIDER "" "HEADER;FUNCTION" "SOURCES")
    if(PROVIDER_UNPARSED_ARGUMENTS OR PROVIDER_KEYWORDS_MISSING_VALUES OR
        NOT PROVIDER_HEADER OR NOT PROVIDER_FUNCTION)
        message(FATAL_ERROR "aniparse_contract_provider(${target}) requires HEADER and FUNCTION")
    endif()
    set(sources "")
    foreach(source IN LISTS PROVIDER_SOURCES)
        get_filename_component(path "${source}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        list(APPEND sources "${path}")
    endforeach()
    set_target_properties(${target} PROPERTIES
        ANIPARSE_CONTRACT_HEADER "${PROVIDER_HEADER}"
        ANIPARSE_CONTRACT_FUNCTION "${PROVIDER_FUNCTION}"
        ANIPARSE_CONTRACT_SOURCES "${sources}"
    )
endfunction()

# Generate explicit references to each provider so static archives can resolve them.
function(add_aniparse_contract_runner target)
    cmake_parse_arguments(PARSE_ARGV 1 RUNNER "" "" "PROVIDERS")
    if(RUNNER_UNPARSED_ARGUMENTS OR RUNNER_KEYWORDS_MISSING_VALUES OR NOT RUNNER_PROVIDERS)
        message(FATAL_ERROR "add_aniparse_contract_runner(${target}) requires PROVIDERS")
    endif()

    set(runner_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(support_dir "${runner_dir}/../../tests")
    if(EXISTS "${runner_dir}/catch_amalgamated.cpp")
        set(support_dir "${runner_dir}")
    endif()
    set(includes "")
    set(calls "")
    set(sources "")
    set(providers "")
    foreach(provider IN LISTS RUNNER_PROVIDERS)
        if(NOT TARGET ${provider})
            message(FATAL_ERROR "Unknown contract provider ${provider}")
        endif()
        get_target_property(implementation ${provider} ALIASED_TARGET)
        if(implementation)
            list(APPEND providers ${implementation})
        else()
            list(APPEND providers ${provider})
        endif()
    endforeach()
    list(REMOVE_DUPLICATES providers)
    foreach(provider IN LISTS providers)
        get_target_property(header ${provider} ANIPARSE_CONTRACT_HEADER)
        get_target_property(registrar ${provider} ANIPARSE_CONTRACT_FUNCTION)
        get_target_property(provider_sources ${provider} ANIPARSE_CONTRACT_SOURCES)
        if(NOT header OR NOT registrar)
            message(FATAL_ERROR "Declare a contract provider for ${provider} before building ${target}")
        endif()
        string(APPEND includes "#include \"${header}\"\n")
        string(APPEND calls "    ${registrar}(store, samples);\n")
        if(provider_sources)
            list(APPEND sources ${provider_sources})
        endif()
    endforeach()
    list(REMOVE_DUPLICATES sources)
    set(registry "${CMAKE_CURRENT_BINARY_DIR}/${target}-sources.cpp")
    file(CONFIGURE OUTPUT "${registry}" @ONLY CONTENT [=[
#include "Runner.hpp"
@includes@
namespace aniparse::contract_tests {

void register_sources(ParserStore& store, std::vector<Sample>& samples) {
@calls@}

} // namespace aniparse::contract_tests
]=])

    add_executable(${target} EXCLUDE_FROM_ALL
        "${runner_dir}/Main.cpp"
        "${runner_dir}/Scenarios.cpp"
        "${support_dir}/catch_amalgamated.cpp"
        "${registry}"
        ${sources}
    )
    target_include_directories(${target} PRIVATE "${runner_dir}" "${support_dir}")
    target_compile_definitions(${target} PRIVATE CATCH_AMALGAMATED_CUSTOM_MAIN)
    target_link_libraries(${target} PRIVATE aniparse::aniparse ${providers})
    set_target_properties(${target} PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
endfunction()
