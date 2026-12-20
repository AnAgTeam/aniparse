file(TO_CMAKE_PATH "$ENV{CLANG_CL}" compiler)
set(CMAKE_C_COMPILER "${compiler}" CACHE FILEPATH "")
set(CMAKE_CXX_COMPILER "${compiler}" CACHE FILEPATH "")
include("$ENV{VCPKG_ROOT}/scripts/toolchains/windows.cmake")
