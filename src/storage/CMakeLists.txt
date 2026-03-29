add_library(dofs_storage STATIC
  in_memory_result_store.cpp
  mysql_result_store.cpp
  store_factory.cpp
  store_json.cpp
)

target_include_directories(dofs_storage
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(dofs_storage
  PUBLIC
    dofs_common
    dofs_signal_processor
)
