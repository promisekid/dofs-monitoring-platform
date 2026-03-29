add_library(dofs_signal_processor STATIC
  signal_pipeline.cpp
)

target_include_directories(dofs_signal_processor
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(dofs_signal_processor
  PUBLIC
    dofs_common
)

if(DOFS_ENABLE_CUDA)
  target_sources(dofs_signal_processor
    PRIVATE
      signal_metrics_cuda.cu
      signal_metrics_cuda.h
  )

  target_link_libraries(dofs_signal_processor
    PRIVATE
      CUDA::cudart
  )

  target_compile_definitions(dofs_signal_processor
    PUBLIC
      DOFS_HAS_CUDA=1
  )

  set_target_properties(dofs_signal_processor PROPERTIES
    CUDA_SEPARABLE_COMPILATION ON
    CUDA_STANDARD 17
    CUDA_STANDARD_REQUIRED ON
  )
else()
  target_compile_definitions(dofs_signal_processor
    PUBLIC
      DOFS_HAS_CUDA=0
  )
endif()
