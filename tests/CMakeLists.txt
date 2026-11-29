add_executable(wavtool tools/wavtool.cpp)
target_compile_options(wavtool PRIVATE /W4 /permissive- /utf-8)
set_target_properties(wavtool PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")
