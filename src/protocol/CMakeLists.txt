add_library(dofs_protocol STATIC
  frame.cpp
)

target_include_directories(dofs_protocol
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(dofs_protocol
  PUBLIC
    dofs_common
)
