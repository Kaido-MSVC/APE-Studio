# ape-core 同時被 GUI（/MD）與 CLI（/MT）連結，因此建置兩種 runtime 變體（規格 2.2）。
# 兩者原始檔與定義完全相同，只差 MSVC_RUNTIME_LIBRARY，不得混用。

set(APE_CORE_SOURCES
    src/core.cpp
    src/json.cpp
    src/batch.cpp
    src/tag.cpp
    src/tag_import.cpp
    src/id3v2.cpp
    src/i18n.cpp)

# 翻譯表：由 lang/<語言>/LC_MESSAGES/ape-studio.po 產生（與 GUI 的 Slint bundled translations 共用）
set(APE_TRANSLATION_LANGUAGES zh_TW ja)
set(APE_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(po_args "")
set(po_files "")
foreach(lang IN LISTS APE_TRANSLATION_LANGUAGES)
    set(po "${APE_LANG_DIR}/${lang}/LC_MESSAGES/ape-studio.po")
    list(APPEND po_args "${lang}=${po}")
    list(APPEND po_files "${po}")
endforeach()
add_custom_command(
    OUTPUT "${APE_GENERATED_DIR}/translations.inc"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${APE_GENERATED_DIR}"
    COMMAND po2cpp "${APE_GENERATED_DIR}/translations.inc" ${po_args}
    DEPENDS po2cpp ${po_files}
    COMMENT "Generating translations.inc"
    VERBATIM)
add_custom_target(ape-translations DEPENDS "${APE_GENERATED_DIR}/translations.inc")

function(ape_add_core target maclib runtime)
    add_library(${target} STATIC ${APE_CORE_SOURCES})
    target_include_directories(${target} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_include_directories(${target} PRIVATE "${APE_GENERATED_DIR}")
    add_dependencies(${target} ape-translations)
    # SDK 標頭只在實作檔使用，不外流給 GUI／CLI
    target_link_libraries(${target} PRIVATE ${maclib})
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    set_target_properties(${target} PROPERTIES MSVC_RUNTIME_LIBRARY "${runtime}")
endfunction()

ape_add_core(ape-core MAC::MACLib "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
ape_add_core(ape-core-static MAC::MACLib-static "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(APEStudio::core ALIAS ape-core)
add_library(APEStudio::core-static ALIAS ape-core-static)
