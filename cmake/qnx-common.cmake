# Shared part of cmake/qnx-x86_64.cmake and cmake/qnx-aarch64le.cmake (QNX SDP 8.0).
#
# C (estopd, gpiosim, estopctl, guardpanel, the safety core) is compiled and
# linked with the SDP's qcc. C++ (zonewatch) is compiled with a host clang++
# against the LLVM libc++ (ABI v1) that QNX's apk ONNX Runtime package was
# built with, and linked by qcc. The SDP's own q++ is GCC 12 with libc++ ABI
# v2: a q++ binary that loads ONNX Runtime ends up with two C++ runtimes in
# one process, and ORT's internal exceptions crash it on model load.
#
# Inputs: QNX_ARCH (set by the per-arch file), QNX_APK_SYSROOT (-D, else $QNX_SYSROOT, else
# ~/qnx-sysroot-<arch>: the apk packages onnxruntime-dev, libc++-dev,
# qnx-sf-base-dev, qnx-sf-camapi, sdl2-compat-dev unpacked into one root).
if(NOT DEFINED ENV{QNX_HOST} OR NOT DEFINED ENV{QNX_TARGET})
  message(FATAL_ERROR "QNX_HOST/QNX_TARGET not set: source ~/qnx800/qnxsdp-env.sh first")
endif()

set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_VERSION 8.0.0)
if(QNX_ARCH STREQUAL "aarch64le")
  set(CMAKE_SYSTEM_PROCESSOR aarch64)
  set(_qnx_v gcc_ntoaarch64le)
  set(_qnx_triple aarch64-unknown-nto)
  set(_qnx_archflags "-march=armv8-a")
  set(_qnx_bin ntoaarch64)
else()
  set(CMAKE_SYSTEM_PROCESSOR x86_64)
  set(_qnx_v gcc_ntox86_64)
  set(_qnx_triple x86_64-pc-nto)
  set(_qnx_archflags "-D__X86_64__")
  set(_qnx_bin ntox86_64)
endif()

# apk sysroot: -DQNX_APK_SYSROOT=<dir>, else $QNX_SYSROOT, else ~/qnx-sysroot-<arch>.
# Built by tools/sysroot/qnx_sysroot.py (README "Build and run", QNX 8.0 section 1).
if(NOT QNX_APK_SYSROOT)
  if(DEFINED ENV{QNX_SYSROOT})
    set(QNX_APK_SYSROOT "$ENV{QNX_SYSROOT}")
  else()
    set(QNX_APK_SYSROOT "$ENV{HOME}/qnx-sysroot-${QNX_ARCH}")
  endif()
endif()
set(QNX_APK_SYSROOT "${QNX_APK_SYSROOT}" CACHE PATH "apk sysroot with onnxruntime, libc++, camapi, SDL2")
if(NOT EXISTS "${QNX_APK_SYSROOT}/usr/include/c++/v1")
  message(FATAL_ERROR "No apk sysroot at ${QNX_APK_SYSROOT}. Run: "
          "python3 -I tools/sysroot/qnx_sysroot.py ${QNX_ARCH} --root ${QNX_APK_SYSROOT}")
endif()
set(QNX_TARGET_DIR "$ENV{QNX_TARGET}")

if(NOT GL_CLANGXX)
  find_program(GL_CLANGXX NAMES clang++-21 clang++-22 clang++-20 clang++ REQUIRED)
endif()
execute_process(COMMAND "${GL_CLANGXX}" -print-resource-dir
                OUTPUT_VARIABLE _clang_res OUTPUT_STRIP_TRAILING_WHITESPACE)

set(CMAKE_C_COMPILER "$ENV{QNX_HOST}/usr/bin/qcc")
set(CMAKE_C_COMPILER_TARGET ${_qnx_v})
set(CMAKE_CXX_COMPILER "${GL_CLANGXX}")
set(CMAKE_CXX_COMPILER_TARGET ${_qnx_triple})
set(CMAKE_AR "$ENV{QNX_HOST}/usr/bin/${_qnx_bin}-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB "$ENV{QNX_HOST}/usr/bin/${_qnx_bin}-ranlib" CACHE FILEPATH "")

# clang has no QNX driver: give it qcc's predefined macros and include order
set(CMAKE_CXX_FLAGS_INIT "-fPIE -fstack-protector-strong -nostdinc -nostdinc++ \
-D__QNX__=800 -D__QNXNTO__ -D__unix__ -D__unix -D__ELF__ -D__LITTLEENDIAN__ -D_QNX_SOURCE ${_qnx_archflags} \
-isystem ${QNX_APK_SYSROOT}/usr/include/c++/v1 -isystem ${QNX_APK_SYSROOT}/usr/include/shims \
-isystem ${_clang_res}/include -isystem ${QNX_TARGET_DIR}/usr/include")
set(CMAKE_C_FLAGS_INIT "-D_QNX_SOURCE")

# qcc links C++ too (QNX crt files, ldqnx, libc), with the apk libc++ ABI v1
set(_qcc "$ENV{QNX_HOST}/usr/bin/qcc -V${_qnx_v}")
# clang marks its objects non-executable-stack and the SDP's crtn.o carries no
# note, so say it explicitly (otherwise ld warns and guesses executable).
set(_qnx_cxxrt "-L${QNX_APK_SYSROOT}/usr/lib -lc++ -lc++abi -llocale -lm -Wl,-z,noexecstack")
set(CMAKE_CXX_LINK_EXECUTABLE
    "${_qcc} <FLAGS> <CMAKE_CXX_LINK_FLAGS> <LINK_FLAGS> <OBJECTS> -o <TARGET> <LINK_LIBRARIES> ${_qnx_cxxrt}")
set(CMAKE_CXX_COMPILER_WORKS TRUE)

# Find libraries in the SDP target first, then the apk sysroot; apk libraries
# resolve their own dependencies inside the sysroot and load from /usr/lib.
set(CMAKE_FIND_ROOT_PATH "${QNX_TARGET_DIR}" "${QNX_TARGET_DIR}/${QNX_ARCH}" "${QNX_APK_SYSROOT}")
list(APPEND CMAKE_PREFIX_PATH "/usr")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT " -Wl,-rpath-link,${QNX_APK_SYSROOT}/usr/lib")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES QNX_ARCH QNX_APK_SYSROOT GL_CLANGXX)
