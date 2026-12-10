include_guard(GLOBAL)

# Compile encoded images into a target. FILES are explicit paths relative to ROOT
# and become lookup keys. KEYED_FILES entries map logical keys to paths (key=path).
# HEADER declares the following function in NAMESPACE:
# std::optional<aniparse::EmbeddedImage> FUNCTION(std::string_view key);
# The generated translation unit stays in the build tree. Python is needed only
# by targets opting into embedding, and runs on the build host when cross compiling.
function(aniparse_embed_images)
    cmake_parse_arguments(PARSE_ARGV 0 EMBED "" "TARGET;ROOT;NAMESPACE;FUNCTION;HEADER;STATIC_HEADER" "FILES;KEYED_FILES")
    if(EMBED_UNPARSED_ARGUMENTS OR EMBED_KEYWORDS_MISSING_VALUES)
        message(FATAL_ERROR "Invalid aniparse_embed_images arguments")
    endif()
    foreach(required TARGET ROOT NAMESPACE FUNCTION HEADER)
        if(NOT EMBED_${required})
            message(FATAL_ERROR "aniparse_embed_images requires ${required}")
        endif()
    endforeach()
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    get_filename_component(root "${EMBED_ROOT}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    set(inputs)
    foreach(image IN LISTS EMBED_FILES)
        list(APPEND inputs "${root}/${image}")
    endforeach()
    set(file_args)
    if(EMBED_FILES)
        list(APPEND file_args --files ${EMBED_FILES})
    endif()
    if(EMBED_KEYED_FILES)
        list(APPEND file_args --keyed-files ${EMBED_KEYED_FILES})
        foreach(entry IN LISTS EMBED_KEYED_FILES)
            if(NOT entry MATCHES "^([^=]+)=(.+)$")
                message(FATAL_ERROR "Expected key=path in KEYED_FILES: ${entry}")
            endif()
            list(APPEND inputs "${root}/${CMAKE_MATCH_2}")
        endforeach()
    endif()
    if(NOT file_args)
        message(FATAL_ERROR "aniparse_embed_images requires FILES or KEYED_FILES")
    endif()
    string(MAKE_C_IDENTIFIER "${EMBED_NAMESPACE}_${EMBED_FUNCTION}" name)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/embedded/${EMBED_TARGET}/${name}.cpp")
    set(generator "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/embed_images.py")
    set(header_args)
    set(outputs "${output}")
    set(header "${EMBED_HEADER}")
    if(EMBED_STATIC_HEADER)
        set(header "${EMBED_STATIC_HEADER}")
        set(include_root "${CMAKE_CURRENT_BINARY_DIR}/embedded/include")
        set(header_output "${include_root}/${header}")
        list(APPEND outputs "${header_output}")
        list(APPEND header_args --header-output "${header_output}")
        target_include_directories(${EMBED_TARGET} PUBLIC "$<BUILD_INTERFACE:${include_root}>")
        get_filename_component(header_directory "${header}" DIRECTORY)
        install(FILES "${header_output}" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/${header_directory}")
    endif()
    add_custom_command(
        OUTPUT ${outputs}
        COMMAND "${Python3_EXECUTABLE}" "${generator}"
            --root "${root}" --output "${output}"
            --namespace "${EMBED_NAMESPACE}" --function "${EMBED_FUNCTION}"
            --header "${header}" ${header_args} ${file_args}
        DEPENDS "${generator}" ${inputs}
        COMMENT "Embedding images for ${EMBED_TARGET} (${EMBED_FUNCTION})"
        VERBATIM
    )
    target_sources(${EMBED_TARGET} PRIVATE "${output}")
endfunction()

# STATIC_HEADER opts into generated consteval lookup; encoded bytes remain in the .cpp.
