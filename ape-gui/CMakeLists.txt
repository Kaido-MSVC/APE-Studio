include(FetchContent)

# Slint 固定為 v1.19.1。啟用 Skia 渲染器：backdrop-blur 目前只有 Skia 支援
# （規格第 3 節「官方標準配置」的唯一例外）。
set(SLINT_FEATURE_RENDERER_SKIA ON CACHE BOOL "" FORCE)

FetchContent_Declare(
    Slint
    GIT_REPOSITORY https://github.com/slint-ui/slint.git
    GIT_TAG v1.19.1
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR api/cpp
    SYSTEM   # Slint 標頭視為外部標頭，避免 /W4 警告淹沒自有程式碼
)
FetchContent_MakeAvailable(Slint)

add_executable(ape-gui WIN32
    src/main.cpp
    src/win32_dialogs.cpp
    src/win32_backdrop.cpp
    src/win32_drop_target.cpp)
slint_target_sources(ape-gui ui/main.slint)

target_link_libraries(ape-gui PRIVATE Slint::Slint APEStudio::core ole32 shell32 dwmapi)
target_compile_definitions(ape-gui PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(ape-gui PRIVATE /permissive- /utf-8)
# /W4 只套用自有原始檔；slint_target_sources 產生的 C++ 維持預設警告等級
set_source_files_properties(
    src/main.cpp src/win32_dialogs.cpp src/win32_backdrop.cpp src/win32_drop_target.cpp
    PROPERTIES COMPILE_OPTIONS /W4)
set_target_properties(ape-gui PROPERTIES
    OUTPUT_NAME ape-studio
    RUNTIME_OUTPUT_DIRECTORY "${APE_STUDIO_BIN_DIR}")

# slint_cpp.dll 複製到執行檔旁
add_custom_command(TARGET ape-gui POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:ape-gui> $<TARGET_FILE_DIR:ape-gui>
    COMMAND_EXPAND_LISTS)
