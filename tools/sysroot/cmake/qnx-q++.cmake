# Toolchain: QNX SDP 8.0 qcc/q++ (GCC 12, libc++ ABI v2) + apk sysroot.
#   cmake -B build -DCMAKE_TOOLCHAIN_FILE=tools/sysroot/cmake/qnx-q++.cmake -DQNX_ARCH=aarch64le
# Use for C code and for the C-ABI apk libraries: camapi, SDL2, ONNX Runtime (its C++
# header is a wrapper over the C API). The OpenCV C++ API will NOT link here (its .so
# files use libc++ ABI v1, std::__1); use qnx-clang-apk.cmake for OpenCV.
# Needs QNX_HOST/QNX_TARGET in the environment (source ~/qnx800/qnxsdp-env.sh).
set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_VERSION 8.0.0)
if(NOT QNX_ARCH)
  set(QNX_ARCH x86_64)
endif()
if(QNX_ARCH STREQUAL "aarch64le")
  set(CMAKE_SYSTEM_PROCESSOR aarch64)
  set(_qnx_v gcc_ntoaarch64le)
else()
  set(CMAKE_SYSTEM_PROCESSOR x86_64)
  set(_qnx_v gcc_ntox86_64)
endif()
if(NOT DEFINED ENV{QNX_HOST})
  message(FATAL_ERROR "source ~/qnx800/qnxsdp-env.sh first")
endif()
set(CMAKE_C_COMPILER   "$ENV{QNX_HOST}/usr/bin/qcc")
set(CMAKE_CXX_COMPILER "$ENV{QNX_HOST}/usr/bin/q++")
set(CMAKE_C_COMPILER_TARGET   ${_qnx_v})
set(CMAKE_CXX_COMPILER_TARGET ${_qnx_v}_cxx)
set(CMAKE_SYSROOT "$ENV{QNX_TARGET}")
include("${CMAKE_CURRENT_LIST_DIR}/qnx-sysroot.cmake")
