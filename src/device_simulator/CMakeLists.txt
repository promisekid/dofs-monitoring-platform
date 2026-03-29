add_executable(dofs_device_simulator
  main.cpp
  simulator_app.cpp
)

target_include_directories(dofs_device_simulator
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(dofs_device_simulator
  PRIVATE
    dofs_common
    dofs_protocol
)
