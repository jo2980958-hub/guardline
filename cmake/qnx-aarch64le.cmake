# CMake toolchain for QNX SDP 8.0, target aarch64le.
#   source ~/qnx800/qnxsdp-env.sh
#   cmake -S . -B build-qnx-aarch64le -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-aarch64le.cmake
# C is built with qcc, C++ (zonewatch) with clang++ against the apk libc++: see qnx-common.cmake.
set(QNX_ARCH aarch64le)
include(${CMAKE_CURRENT_LIST_DIR}/qnx-common.cmake)
