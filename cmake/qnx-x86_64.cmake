# CMake toolchain for QNX SDP 8.0, target x86_64.
#   source ~/qnx800/qnxsdp-env.sh
#   cmake -S . -B build-qnx-x86_64 -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-x86_64.cmake
# C is built with qcc, C++ (zonewatch) with clang++ against the apk libc++: see qnx-common.cmake.
set(QNX_ARCH x86_64)
include(${CMAKE_CURRENT_LIST_DIR}/qnx-common.cmake)
