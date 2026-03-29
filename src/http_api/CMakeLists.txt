add_library(dofs_http_api STATIC
  http_server.cpp
)

target_include_directories(dofs_http_api
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(dofs_http_api
  PUBLIC
    dofs_common
)
