cmake_minimum_required(VERSION 3.16)
project(guardline C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  set(GL_QNX ON)
else()
  set(GL_QNX OFF)
endif()

option(GL_BUILD_VISION "Build the camera/inference process (needs ONNX Runtime)" ON)
option(GL_BUILD_PANEL "Build the SDL2 operator panel" ON)

add_compile_options(-Wall -Wextra $<$<COMPILE_LANGUAGE:C>:-Werror=implicit-function-declaration>)

# ---- portable safety core ----------------------------------------------
add_library(glcore STATIC core/gl_core.c core/gl_config.c core/gl_requests.c core/gl_text.c)
target_include_directories(glcore PUBLIC include core)

enable_testing()
add_executable(test_core tests/test_core.c)
target_link_libraries(test_core glcore)
add_test(NAME core COMMAND test_core)
add_executable(test_core_inputs tests/test_core_inputs.c)
target_link_libraries(test_core_inputs glcore)
add_test(NAME core_inputs COMMAND test_core_inputs)

# ---- driver layer shared by QNX and host front ends ---------------------
add_library(gldriver STATIC driver/gl_driver.c driver/gl_pins.c)
target_include_directories(gldriver PUBLIC driver)
target_link_libraries(gldriver PUBLIC glcore)
find_package(Threads REQUIRED)
target_link_libraries(gldriver PUBLIC Threads::Threads)

if(GL_QNX)
  # ---- QNX: the product -------------------------------------------------
  add_library(glclient STATIC client/gl_client_qnx.c client/gl_client_common.c client/gl_channel.c)
  target_include_directories(glclient PUBLIC client include)
  target_link_libraries(glclient PUBLIC glcore)

  add_executable(estopd driver/qnx/estopd.c driver/qnx/estopd_io.c driver/qnx/estopd_setup.c
                      driver/qnx/hw_rpigpio.c driver/qnx/inputs.c)
  target_include_directories(estopd PRIVATE driver/qnx)
  # secpol: secpol_resmgr_attach(), secpol_transition_type(), set_ids_from_arg(); slog2: logging
  target_link_libraries(estopd gldriver secpol slog2)
  # embed target/estopd.use so `use estopd` prints the options on the target
  find_program(QNX_USEMSG usemsg HINTS $ENV{QNX_HOST}/usr/bin)
  if(NOT QNX_USEMSG)
    message(FATAL_ERROR "usemsg not found: source qnxsdp-env.sh first")
  endif()
  add_custom_command(TARGET estopd POST_BUILD
                     COMMAND ${QNX_USEMSG} $<TARGET_FILE:estopd> ${CMAKE_SOURCE_DIR}/target/estopd.use VERBATIM)

  add_executable(gpiosim gpiosim/gpiosim.c)
  target_include_directories(gpiosim PRIVATE driver/qnx)
  target_link_libraries(gpiosim gldriver)

  # keeps the file camera's recreated playback threads above the -P 20 cap (QEMU secpol path)
  add_executable(sensorwatch sensorwatch/sensorwatch.c)
  target_link_libraries(sensorwatch slog2)
else()
  # ---- Linux host adapter: tests, measurement, UI work --------------------
  add_library(glsim STATIC sim/gl_simgpio.c)
  target_include_directories(glsim PUBLIC sim)

  add_library(glclient STATIC client/gl_client_host.c client/gl_client_common.c client/gl_channel.c)
  target_include_directories(glclient PUBLIC client include)
  target_link_libraries(glclient PUBLIC glcore glsim)

  add_executable(estopd_host driver/host/estopd_host.c)
  target_include_directories(estopd_host PRIVATE client)
  target_link_libraries(estopd_host gldriver glsim)

  add_executable(plantsim sim/plantsim.c)
  target_link_libraries(plantsim gldriver glsim)
endif()

add_executable(estopctl tools/estopctl.c)
target_link_libraries(estopctl glclient gldriver)
if(NOT GL_QNX)
  target_link_libraries(estopctl glsim)
endif()

if(NOT GL_QNX)
  add_library(glrig STATIC bench/rig.c)
  target_include_directories(glrig PUBLIC bench)
  target_compile_definitions(glrig PRIVATE GL_BIN_DIR="${CMAKE_BINARY_DIR}")
  target_link_libraries(glrig PUBLIC glclient gldriver glsim)

  add_executable(test_host_e2e tests/test_host_e2e.c)
  target_include_directories(test_host_e2e PRIVATE tests)
  target_link_libraries(test_host_e2e glrig)
  add_test(NAME host_e2e COMMAND test_host_e2e)
  set_tests_properties(host_e2e PROPERTIES TIMEOUT 120)
endif()

if(NOT GL_QNX)
  add_executable(latency bench/latency.c)
  target_link_libraries(latency glrig)
endif()

# ---- vision process ----------------------------------------------------
add_library(glvision STATIC vision/vision.cpp)
target_include_directories(glvision PUBLIC vision include)

add_executable(test_vision tests/test_vision.cpp vision/source_ffmpeg.cpp)
target_include_directories(test_vision PRIVATE tests)
target_link_libraries(test_vision glvision)
add_test(NAME vision COMMAND test_vision WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

if(GL_BUILD_VISION)
  # Host: tools/fetch-deps.sh puts ONNX Runtime in .deps/. QNX: the onnxruntime
  # apk in the sysroot given by QNX_APK_SYSROOT (see cmake/qnx-common.cmake).
  set(GL_ORT_ROOT "${CMAKE_SOURCE_DIR}/.deps/onnxruntime-linux-x64-1.24.4" CACHE PATH "ONNX Runtime root")
  if(GL_QNX)
    find_path(ORT_INCLUDE onnxruntime_cxx_api.h PATH_SUFFIXES include/onnxruntime onnxruntime)
    find_library(ORT_LIB onnxruntime)
  else()
    find_path(ORT_INCLUDE onnxruntime_cxx_api.h PATHS ${GL_ORT_ROOT}/include NO_DEFAULT_PATH)
    find_library(ORT_LIB onnxruntime PATHS ${GL_ORT_ROOT}/lib NO_DEFAULT_PATH)
  endif()
  if(ORT_INCLUDE AND ORT_LIB)
    add_executable(zonewatch vision/zonewatch.cpp vision/source_ffmpeg.cpp vision/detector_ort.cpp)
    target_include_directories(zonewatch PRIVATE ${ORT_INCLUDE})
    target_link_libraries(zonewatch glvision glclient ${ORT_LIB})
    if(GL_QNX)
      find_path(CAMAPI_INCLUDE camera/camera_api.h REQUIRED)
      find_library(CAMAPI_LIB camapi REQUIRED)
      target_sources(zonewatch PRIVATE vision/qnx/source_camapi.cpp)
      target_include_directories(zonewatch PRIVATE ${CAMAPI_INCLUDE})
      target_link_libraries(zonewatch ${CAMAPI_LIB})
    endif()
    if(NOT GL_QNX)
      target_link_libraries(zonewatch rt)
      set_target_properties(zonewatch PROPERTIES BUILD_RPATH ${GL_ORT_ROOT}/lib)
    endif()
  else()
    message(WARNING "ONNX Runtime not found: zonewatch not built (run tools/fetch-deps.sh)")
  endif()
endif()

if(NOT GL_QNX)
  add_test(NAME target_files COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/test_target_files.py)
  add_test(NAME qnx_static COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/test_qnx_static.py)
endif()

if(NOT GL_QNX AND TARGET zonewatch)
  add_test(NAME replay_courtyard COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/test_replay.py ${CMAKE_BINARY_DIR})
  add_test(NAME replay_parity COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/test_replay_parity.py)
  set_tests_properties(replay_courtyard PROPERTIES TIMEOUT 120)
endif()

# ---- operator panel ------------------------------------------------------
if(GL_BUILD_PANEL)
  find_package(SDL2 QUIET)
  if(SDL2_FOUND)
    add_executable(guardpanel panel/guardpanel.c panel/panel_gfx.c)
    target_include_directories(guardpanel PRIVATE panel ${SDL2_INCLUDE_DIRS})
    target_link_libraries(guardpanel glclient ${SDL2_LIBRARIES} m)
    if(NOT GL_QNX)
      target_link_libraries(guardpanel rt)
      target_compile_definitions(guardpanel PRIVATE GL_FONT_DIR="${CMAKE_SOURCE_DIR}/panel/fonts")
    endif()
    install(DIRECTORY panel/fonts/ DESTINATION share/guardline/fonts)
    if(NOT GL_QNX)
      add_test(NAME panel COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/test_panel.py ${CMAKE_BINARY_DIR})
    endif()
  else()
    message(WARNING "SDL2 not found: guardpanel not built")
  endif()
endif()
