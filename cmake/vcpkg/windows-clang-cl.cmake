file(TO_CMAKE_PATH "$ENV{CLANG_CL}" compiler)
set(CMAKE_C_COMPILER "${compiler}" CACHE FILEPATH "")
set(CMAKE_CXX_COMPILER "${compiler}" CACHE FILEPATH "")
# The vcpkg toolchain path also survives CMake's nested try_compile projects.
get_filename_component(vcpkg_buildsystems "${CMAKE_TOOLCHAIN_FILE}" DIRECTORY)
include("${vcpkg_buildsystems}/../toolchains/windows.cmake")
