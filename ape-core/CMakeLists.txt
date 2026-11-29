# ape-core 同時被 GUI（/MD）與 CLI（/MT）連結，因此建置兩種 runtime 變體（規格 2.2）。
# 兩者原始檔與定義完全相同，只差 MSVC_RUNTIME_LIBRARY，不得混用。

set(APE_CORE_SOURCES
    src/core.cpp
    src/json.cpp
    src/batch.cpp
    src/tag.cpp)

function(ape_add_core target maclib runtime)
    add_library(${target} STATIC ${APE_CORE_SOURCES})
    target_include_directories(${target} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    # SDK 標頭只在實作檔使用，不外流給 GUI／CLI
    target_link_libraries(${target} PRIVATE ${maclib})
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    set_target_properties(${target} PROPERTIES MSVC_RUNTIME_LIBRARY "${runtime}")
endfunction()

ape_add_core(ape-core MAC::MACLib "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
ape_add_core(ape-core-static MAC::MACLib-static "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(APEStudio::core ALIAS ape-core)
add_library(APEStudio::core-static ALIAS ape-core-static)
