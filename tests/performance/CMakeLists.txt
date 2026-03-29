add_executable(dofs_pipeline_benchmark
  pipeline_benchmark.cpp
)

target_link_libraries(dofs_pipeline_benchmark
  PRIVATE
    dofs_signal_processor
)
