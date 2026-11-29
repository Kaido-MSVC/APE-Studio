# 建置期工具（不放入發布資料夾）
add_executable(po2cpp po2cpp/po2cpp.cpp)
target_compile_options(po2cpp PRIVATE /W4 /permissive- /utf-8)
set_target_properties(po2cpp PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")
