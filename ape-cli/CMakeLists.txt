add_executable(ape-cli src/main.cpp)
target_link_libraries(ape-cli PRIVATE APEStudio::core)
target_compile_definitions(ape-cli PRIVATE UNICODE _UNICODE
    APE_STUDIO_VERSION="${PROJECT_VERSION}")
target_compile_options(ape-cli PRIVATE /W4 /permissive- /utf-8)
target_link_options(ape-cli PRIVATE /ENTRY:wmainCRTStartup)
set_target_properties(ape-cli PROPERTIES
    OUTPUT_NAME ape-studio-cli
    RUNTIME_OUTPUT_DIRECTORY "${APE_STUDIO_BIN_DIR}")
