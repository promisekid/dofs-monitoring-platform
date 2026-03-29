add_executable(dofs_ingest_server
  main.cpp
  server_app.cpp
)

target_include_directories(dofs_ingest_server
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(dofs_ingest_server
  PRIVATE
    dofs_common
    dofs_http_api
    dofs_protocol
    dofs_signal_processor
    dofs_storage
)
