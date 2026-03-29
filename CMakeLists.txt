cmake_minimum_required(VERSION 3.24)

project(
  dofs_monitoring_platform
  VERSION 0.2.0
  DESCRIPTION "DOFS monitoring and alerting platform"
  LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DOFS_BUILD_TESTS "Build unit tests" ON)
option(DOFS_BUILD_DESKTOP "Build desktop shell" ON)
option(DOFS_ENABLE_QT_DESKTOP "Enable Qt Widgets desktop application" OFF)
option(DOFS_ENABLE_CUDA "Enable CUDA acceleration for signal processing benchmarks" OFF)
set(DOFS_QT_ROOT "" CACHE PATH "Qt desktop root directory containing lib/cmake/Qt6")
set(DOFS_CUDA_ARCHITECTURES "native" CACHE STRING "CUDA architectures for nvcc")

if(DOFS_ENABLE_CUDA)
  if(MSVC)
    string(APPEND CMAKE_CUDA_FLAGS " -allow-unsupported-compiler")
  endif()
  enable_language(CUDA)
  find_package(CUDAToolkit REQUIRED)
  if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES OR CMAKE_CUDA_ARCHITECTURES STREQUAL "")
    set(CMAKE_CUDA_ARCHITECTURES "${DOFS_CUDA_ARCHITECTURES}")
  endif()
endif()

if(MSVC)
  add_compile_options(
    $<$<COMPILE_LANGUAGE:CXX>:/W4>
    $<$<COMPILE_LANGUAGE:CXX>:/permissive->
    $<$<COMPILE_LANGUAGE:CXX>:/EHsc>
    $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>
  )
else()
  add_compile_options(
    $<$<COMPILE_LANGUAGE:CXX>:-Wall>
    $<$<COMPILE_LANGUAGE:CXX>:-Wextra>
    $<$<COMPILE_LANGUAGE:CXX>:-Wpedantic>
  )
endif()

add_subdirectory(src/common)
add_subdirectory(src/protocol)
add_subdirectory(src/signal_processor)
add_subdirectory(src/storage)
add_subdirectory(src/http_api)
add_subdirectory(src/ingest_server)
add_subdirectory(src/device_simulator)

if(DOFS_BUILD_DESKTOP)
  add_subdirectory(src/app_desktop)
endif()

if(DOFS_BUILD_TESTS)
  include(CTest)
  enable_testing()
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_subdirectory(tests/unit)
  add_subdirectory(tests/integration)
  add_subdirectory(tests/performance)
endif()
