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

# 標籤轉換測試用的 EAC 實際檔案（規格 5.5.5）。只讀取並複製到 test-work；找不到時略過該組測試。
set(APE_STUDIO_EAC_SAMPLE "D:/music/Carmen-Fantasie/02 Légende en sol mineur, op. 17.wav"
    CACHE FILEPATH "EAC 抓取、含 LIST INFO 與 ID3v2.3 的 WAV（唯讀使用）")

find_program(APE_STUDIO_PWSH NAMES pwsh REQUIRED)

add_test(NAME integration
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/run-tests.ps1"
            -BinDir "${APE_STUDIO_BIN_DIR}"
            -RefDir "${CMAKE_BINARY_DIR}/reference"
            -WorkDir "${CMAKE_BINARY_DIR}/test-work"
            -OfficialMac "${APE_STUDIO_OFFICIAL_MAC}"
            -EacSample "${APE_STUDIO_EAC_SAMPLE}")
# 安全測試若觸發 SDK 的無限迴圈會卡住，設定逾時讓測試失敗而不是無限等待
set_tests_properties(integration PROPERTIES TIMEOUT 600)

# GUI 與 CLI 一致性、渲染器備援（需要互動式桌面；只建置 CLI 時略過）
if(APE_STUDIO_BUILD_GUI)
    add_test(NAME gui
        COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/gui-tests.ps1"
                -BinDir "${APE_STUDIO_BIN_DIR}"
                -RefDir "${CMAKE_BINARY_DIR}/reference"
                -WorkDir "${CMAKE_BINARY_DIR}/test-work")
    set_tests_properties(gui PROPERTIES TIMEOUT 900 RUN_SERIAL TRUE)
endif()

# 翻譯表完整性：GUI 與 CLI 用到的每個原文都有繁中與日文翻譯
add_test(NAME translations
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/check-translations.ps1"
            -Root "${PROJECT_SOURCE_DIR}")
