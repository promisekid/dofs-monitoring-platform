include(FetchContent)

FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(dofs_unit_tests
  blocking_queue_test.cpp
  frame_codec_test.cpp
  storage_result_store_test.cpp
  signal_pipeline_test.cpp
  version_test.cpp
)

target_link_libraries(dofs_unit_tests
  PRIVATE
    dofs_common
    dofs_protocol
    dofs_signal_processor
    dofs_storage
    GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(dofs_unit_tests)
