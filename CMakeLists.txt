cmake_minimum_required(VERSION 4.5)

project(APEStudio
    VERSION 1.0.0
    DESCRIPTION "Monkey's Audio (APE) encoder, decoder and tag manager"
    LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "APE Studio 目前只支援 Windows。")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 發布用執行檔與 DLL 集中輸出到 bin/，方便直接執行與計算 Release 資料夾容量。
# 不使用全域 CMAKE_RUNTIME_OUTPUT_DIRECTORY，以免 slint-compiler.exe 等建置工具混入。
set(APE_STUDIO_BIN_DIR "${CMAKE_BINARY_DIR}/bin")

option(APE_STUDIO_BUILD_GUI "建置 Slint GUI（需要 Rust 工具鏈）" ON)
option(APE_STUDIO_BUILD_TESTS "建置測試與比對工具" ON)
# AddressSanitizer 建置（只用於惡意測試檔的記憶體安全檢查，不發布）：CMakePresets.json 的 asan preset
option(APE_STUDIO_ASAN "以 MSVC /fsanitize=address 建置（含 SDK）" OFF)
if(APE_STUDIO_ASAN)
    add_compile_options(/fsanitize=address /Zi)
    add_link_options(/INCREMENTAL:NO /DEBUG)
endif()

# 執行檔的版本資源（VERSIONINFO 與圖示）；版本取自 project()，與 MSI 的 ProductVersion 一致
function(ape_add_version_resource target filename description icon)
    set(APE_RC_FILENAME "${filename}")
    set(APE_RC_DESCRIPTION "${description}")
    if(icon)
        set(APE_RC_ICON_LINE "1 ICON \"${icon}\"")
    else()
        set(APE_RC_ICON_LINE "")
    endif()
    set(rc "${CMAKE_CURRENT_BINARY_DIR}/${target}-version.rc")
    configure_file("${PROJECT_SOURCE_DIR}/cmake/version.rc.in" "${rc}" @ONLY)
    target_sources(${target} PRIVATE "${rc}")
    set(manifest "${PROJECT_SOURCE_DIR}/cmake/long-path-aware.manifest")
    target_link_options(${target} PRIVATE "/MANIFESTINPUT:${manifest}")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${manifest}")
endfunction()

# 三語系翻譯（GUI 與 CLI 共用）：lang/<語言>/LC_MESSAGES/ape-studio.po
set(APE_LANG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lang")

add_subdirectory(third_party)
add_subdirectory(tools)
add_subdirectory(ape-core)
add_subdirectory(ape-cli)

if(APE_STUDIO_BUILD_GUI)
    add_subdirectory(ape-gui)
endif()

if(APE_STUDIO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
