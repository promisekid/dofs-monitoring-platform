add_library(dofs_common STATIC
  log.cpp
  time_utils.cpp
  utf8_console.cpp
  version.cpp
  winsock_utils.cpp
)

target_include_directories(dofs_common
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(WIN32)
  target_link_libraries(dofs_common PUBLIC ws2_32)
endif()
