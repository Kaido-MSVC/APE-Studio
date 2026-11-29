add_executable(ape-cli src/main.cpp)
# CLI 以 /MT 靜態連結 CRT，單一執行檔即可執行（規格 2.2）
target_link_libraries(ape-cli PRIVATE APEStudio::core-static)
target_compile_definitions(ape-cli PRIVATE UNICODE _UNICODE
    APE_STUDIO_VERSION="${PROJECT_VERSION}")
target_compile_options(ape-cli PRIVATE /W4 /permissive- /utf-8)
target_link_options(ape-cli PRIVATE /ENTRY:wmainCRTStartup)
ape_add_version_resource(ape-cli ape-studio-cli.exe "APE Studio CLI" "${PROJECT_SOURCE_DIR}/ape-gui/res/app.ico")
set_target_properties(ape-cli PROPERTIES
    OUTPUT_NAME ape-studio-cli
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${APE_STUDIO_BIN_DIR}")
