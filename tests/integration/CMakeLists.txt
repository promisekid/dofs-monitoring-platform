add_test(
  NAME dofs_integration_smoke
  COMMAND
    ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/smoke_test.py
    --server $<TARGET_FILE:dofs_ingest_server>
    --simulator $<TARGET_FILE:dofs_device_simulator>
    --desktop $<TARGET_FILE:dofs_app_desktop>
)
