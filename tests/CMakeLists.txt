add_executable(wavtool tools/wavtool.cpp)
target_compile_options(wavtool PRIVATE /W4 /permissive- /utf-8)
target_link_options(wavtool PRIVATE /ENTRY:wmainCRTStartup)
set_target_properties(wavtool PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")

add_executable(core_tests core_tests.cpp)
target_link_libraries(core_tests PRIVATE APEStudio::core)
target_compile_options(core_tests PRIVATE /W4 /permissive- /utf-8)
target_link_options(core_tests PRIVATE /ENTRY:wmainCRTStartup)
set_target_properties(core_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")

# 交叉驗證使用官方發布版 MAC.exe（唯讀使用，不在其資料夾寫入任何檔案）。
# 路徑含空白與單引號；CMake 以整個字串傳給 ctest，測試腳本一律以 -LiteralPath 處理。
set(APE_STUDIO_OFFICIAL_MAC "D:/Program Files/Monkey's Audio x64/MAC.exe"
    CACHE FILEPATH "官方發布版 Monkey's Audio MAC.exe（13.50）")

find_program(APE_STUDIO_PWSH NAMES pwsh REQUIRED)

add_test(NAME integration
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/run-tests.ps1"
            -BinDir "${APE_STUDIO_BIN_DIR}"
            -RefDir "${CMAKE_BINARY_DIR}/reference"
            -WorkDir "${CMAKE_BINARY_DIR}/test-work"
            -OfficialMac "${APE_STUDIO_OFFICIAL_MAC}")
# 安全測試若觸發 SDK 的無限迴圈會卡住，設定逾時讓測試失敗而不是無限等待
set_tests_properties(integration PROPERTIES TIMEOUT 600)
