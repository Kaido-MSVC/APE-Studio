add_executable(wavtool tools/wavtool.cpp)
target_compile_options(wavtool PRIVATE /W4 /permissive- /utf-8)
target_link_options(wavtool PRIVATE /ENTRY:wmainCRTStartup)
set_target_properties(wavtool PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")

# Ctrl+Break 測試器（0.1.1 第 4 項：CLI tag 批次取消）
add_executable(ctrlbreak tools/ctrlbreak.cpp)
target_compile_options(ctrlbreak PRIVATE /W4 /permissive- /utf-8)
target_compile_definitions(ctrlbreak PRIVATE UNICODE _UNICODE)
target_link_options(ctrlbreak PRIVATE /ENTRY:wmainCRTStartup)
set_target_properties(ctrlbreak PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")

# 直接驗證 SDK 讀取與拒絕錯誤 seek table 的行為，只在 ASan 測試中執行。
add_executable(sdk_seek_repro tools/sdk_seek_repro.cpp)
target_link_libraries(sdk_seek_repro PRIVATE MAC::MACLib)
target_compile_options(sdk_seek_repro PRIVATE /W3 /utf-8)
target_link_options(sdk_seek_repro PRIVATE /ENTRY:wmainCRTStartup)
set_target_properties(sdk_seek_repro PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")

# GUI 的資料處理（標籤編輯、背景工作對象、封面預覽上限）；不需要 Slint，只建置 CLI 時也可執行
add_executable(gui_logic_tests gui_logic_tests.cpp
    "${PROJECT_SOURCE_DIR}/ape-gui/src/tag_edit.cpp"
    "${PROJECT_SOURCE_DIR}/ape-gui/src/cover_image.cpp")
target_link_libraries(gui_logic_tests PRIVATE APEStudio::core ole32 windowscodecs psapi)
target_compile_definitions(gui_logic_tests PRIVATE UNICODE _UNICODE)
target_compile_options(gui_logic_tests PRIVATE /W4 /permissive- /utf-8)
target_link_options(gui_logic_tests PRIVATE /ENTRY:wmainCRTStartup)
set_target_properties(gui_logic_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")

add_executable(core_tests core_tests.cpp)
target_include_directories(core_tests PRIVATE "${PROJECT_SOURCE_DIR}/ape-core/src")
target_link_libraries(core_tests PRIVATE APEStudio::core)
target_compile_options(core_tests PRIVATE /W4 /permissive- /utf-8)
target_link_options(core_tests PRIVATE /ENTRY:wmainCRTStartup)
set_target_properties(core_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")

add_executable(p0_tag_tests p0_tag_tests.cpp)
target_include_directories(p0_tag_tests PRIVATE "${PROJECT_SOURCE_DIR}/ape-core/src")
target_link_libraries(p0_tag_tests PRIVATE APEStudio::core)
target_compile_options(p0_tag_tests PRIVATE /W4 /permissive- /utf-8)
set_target_properties(p0_tag_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")

# 交叉驗證使用官方發布版 MAC.exe（唯讀使用，不在其資料夾寫入任何檔案）。
# 路徑含空白與單引號；CMake 以整個字串傳給 ctest，測試腳本一律以 -LiteralPath 處理。
set(APE_STUDIO_OFFICIAL_MAC "D:/Program Files/Monkey's Audio x64/MAC.exe"
    CACHE FILEPATH "官方發布版 Monkey's Audio MAC.exe（13.61 或相容性基準 13.50）")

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

# 0.1.1 安全修正的回歸測試：來源保護、CLI 取消、APL 與 seek table 惡意檔、標籤寫入限制、GUI 資料處理
if(APE_STUDIO_ASAN)
    set(ape_security_asan_arg -Asan)
endif()
add_test(NAME security
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/security-tests.ps1"
            -BinDir "${APE_STUDIO_BIN_DIR}"
            -RefDir "${CMAKE_BINARY_DIR}/reference"
            -WorkDir "${CMAKE_BINARY_DIR}/test-work" ${ape_security_asan_arg})
set_tests_properties(security PROPERTIES TIMEOUT 600)

add_test(NAME p0_data_preservation
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/p0-tests.ps1"
            -BinDir "${APE_STUDIO_BIN_DIR}" -RefDir "${CMAKE_BINARY_DIR}/reference"
            -WorkDir "${CMAKE_BINARY_DIR}/test-work" -GuiEnabled $<BOOL:${APE_STUDIO_BUILD_GUI}>)
set_tests_properties(p0_data_preservation PROPERTIES TIMEOUT 420 RUN_SERIAL TRUE)

add_test(NAME p1_core_features
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/p1-tests.ps1"
            -BinDir "${APE_STUDIO_BIN_DIR}" -WorkDir "${CMAKE_BINARY_DIR}/test-work"
            -GuiEnabled $<BOOL:${APE_STUDIO_BUILD_GUI}>)
set_tests_properties(p1_core_features PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)

add_test(NAME p2_format_compatibility
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/p2-tests.ps1"
            -BinDir "${APE_STUDIO_BIN_DIR}" -WorkDir "${CMAKE_BINARY_DIR}/test-work"
            -GuiEnabled $<BOOL:${APE_STUDIO_BUILD_GUI}>)
set_tests_properties(p2_format_compatibility PROPERTIES TIMEOUT 420 RUN_SERIAL TRUE)

add_test(NAME p3_gui_cli
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/p3-tests.ps1"
            -BinDir "${APE_STUDIO_BIN_DIR}" -RefDir "${CMAKE_BINARY_DIR}/reference"
            -WorkDir "${CMAKE_BINARY_DIR}/test-work" -GuiEnabled $<BOOL:${APE_STUDIO_BUILD_GUI}>)
set_tests_properties(p3_gui_cli PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)

# 翻譯表完整性：GUI 與 CLI 用到的每個原文都有繁中與日文翻譯
add_test(NAME translations
    COMMAND "${APE_STUDIO_PWSH}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/check-translations.ps1"
            -Root "${PROJECT_SOURCE_DIR}")
