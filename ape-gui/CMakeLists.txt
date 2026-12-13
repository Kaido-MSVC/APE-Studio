include(FetchContent)

# Slint 固定為 v1.19.1。啟用 Skia 渲染器：backdrop-blur 目前只有 Skia 支援
# （規格第 3 節「官方標準配置」的唯一例外）。femtovg 維持官方預設（開啟），作為備援渲染器。
set(SLINT_FEATURE_RENDERER_SKIA ON CACHE BOOL "" FORCE)

FetchContent_Declare(
    Slint
    GIT_REPOSITORY https://github.com/slint-ui/slint.git
    GIT_TAG v1.19.1
    GIT_SHALLOW TRUE
    # 先取得原始碼，套用專案鎖定檔後再載入 C++ 建置。
    SOURCE_SUBDIR ape-studio-populate-only
    SYSTEM   # Slint 標頭視為外部標頭，避免 /W4 警告淹沒自有程式碼
)
FetchContent_MakeAvailable(Slint)
set(ape_slint_lock "${PROJECT_SOURCE_DIR}/third_party/slint/Cargo.lock")
if(FETCHCONTENT_SOURCE_DIR_SLINT)
    file(SHA256 "${ape_slint_lock}" ape_slint_lock_hash)
    file(SHA256 "${slint_SOURCE_DIR}/Cargo.lock" slint_lock_hash)
    if(NOT slint_lock_hash STREQUAL ape_slint_lock_hash)
        message(FATAL_ERROR "指定的 Slint 原始碼未使用 APE Studio 的 Cargo.lock。")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${ape_slint_lock}" "${slint_SOURCE_DIR}/Cargo.lock")
else()
    configure_file("${ape_slint_lock}" "${slint_SOURCE_DIR}/Cargo.lock" COPYONLY)
endif()
add_subdirectory("${slint_SOURCE_DIR}/api/cpp" "${slint_BINARY_DIR}" SYSTEM)
set_property(TARGET slint_cpp slint-compiler APPEND PROPERTY
    INTERFACE_CORROSION_CARGO_FLAGS --locked)

set(APE_GUI_SOURCES
    src/main.cpp
    src/settings.cpp
    src/renderer.cpp
    src/cover_image.cpp
    src/queue_controller.cpp
    src/tag_controller.cpp
    src/tag_edit.cpp
    src/info_controller.cpp
    src/win32_dialogs.cpp
    src/win32_backdrop.cpp
    src/win32_drop_target.cpp)

add_executable(ape-gui WIN32 ${APE_GUI_SOURCES})
slint_target_sources(ape-gui ui/main.slint)
ape_add_version_resource(ape-gui ape-studio.exe "APE Studio" "${CMAKE_CURRENT_SOURCE_DIR}/res/app.ico")

# 三語系：與 CLI 共用 lang/<語言>/LC_MESSAGES/ape-studio.po（Slint bundled translations）。
# 不使用預設的翻譯 context，讓同一個 msgid 在 .slint 與 C++ 共用一筆翻譯。
set_target_properties(ape-gui PROPERTIES
    SLINT_BUNDLE_TRANSLATIONS "${APE_LANG_DIR}"
    SLINT_TRANSLATION_DOMAIN "ape-studio"
    SLINT_NO_DEFAULT_TRANSLATION_CONTEXT ON)

target_link_libraries(ape-gui PRIVATE Slint::Slint APEStudio::core ole32 shell32 dwmapi windowscodecs)
target_compile_definitions(ape-gui PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    APE_STUDIO_VERSION="${PROJECT_VERSION}")
target_compile_options(ape-gui PRIVATE /permissive- /utf-8)
# /W4 只套用自有原始檔；slint_target_sources 產生的 C++ 維持預設警告等級
set_source_files_properties(${APE_GUI_SOURCES} PROPERTIES COMPILE_OPTIONS /W4)
set_target_properties(ape-gui PROPERTIES
    OUTPUT_NAME ape-studio
    RUNTIME_OUTPUT_DIRECTORY "${APE_STUDIO_BIN_DIR}")

# slint_cpp.dll 複製到執行檔旁
add_custom_command(TARGET ape-gui POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:ape-gui> $<TARGET_FILE_DIR:ape-gui>
    COMMAND_EXPAND_LISTS)
