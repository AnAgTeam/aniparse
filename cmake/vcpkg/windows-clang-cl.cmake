file(TO_CMAKE_PATH "$ENV{CLANG_CL}" compiler)
set(CMAKE_C_COMPILER "${compiler}" CACHE FILEPATH "")
set(CMAKE_CXX_COMPILER "${compiler}" CACHE FILEPATH "")
# Ninja's resource dependency scan forwards these flags to clang-cl.
set(CMAKE_RC_FLAGS "/DWIN32" CACHE STRING "Resource compiler flags")
# This file is included by vcpkg.cmake, including in its nested compiler probes.
get_filename_component(vcpkg_buildsystems "${CMAKE_PARENT_LIST_FILE}" DIRECTORY)
include("${vcpkg_buildsystems}/../toolchains/windows.cmake")
