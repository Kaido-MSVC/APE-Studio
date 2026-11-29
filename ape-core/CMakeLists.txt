add_library(ape-core STATIC src/core.cpp)
add_library(APEStudio::core ALIAS ape-core)

target_include_directories(ape-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
# SDK 標頭只在實作檔使用，不外流給 GUI／CLI
target_link_libraries(ape-core PRIVATE MAC::MACLib)
target_compile_options(ape-core PRIVATE /W4 /permissive- /utf-8)
