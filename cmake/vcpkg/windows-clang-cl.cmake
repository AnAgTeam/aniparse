file(TO_CMAKE_PATH "$ENV{CLANG_CL}" compiler)
set(CMAKE_C_COMPILER "${compiler}" CACHE FILEPATH "")
set(CMAKE_CXX_COMPILER "${compiler}" CACHE FILEPATH "")
include("${_VCPKG_ROOT_DIR}/scripts/toolchains/windows.cmake")
