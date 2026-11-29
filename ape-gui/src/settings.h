#pragma once

#include <filesystem>
#include <string>

namespace ape_gui {

// 資料位置：設定在 %APPDATA%\APE Studio，渲染器狀態（啟動標記、失敗紀錄）在 %LOCALAPPDATA%\APE Studio。
// 環境變數 APE_STUDIO_DATA_DIR 可把兩者改到同一個資料夾（測試用，避免動到使用者的設定）。
struct AppPaths {
    std::filesystem::path roaming;
    std::filesystem::path local;
};
AppPaths app_paths();

// settings.ini：UTF-8、每行 key=value
struct AppSettings {
    int theme = 0;            // 0 跟隨系統、1 淺色、2 深色
    int transparency = 0;     // 0 毛玻璃、1 系統 Mica、2 關閉
    int renderer = 0;         // 0 自動、1 Skia、2 femtovg
    std::string language = "system";  // system、en、zh_TW、ja
    int jobs = 0;             // 0 自動
    int threads = 1;
    bool open_output_when_done = true;
    bool import_tags = true;  // encode 時把 ID3v2／LIST INFO 轉成 APEv2 標籤（規格 5.5.5）

    int mode = 0;             // 0 encode、1 decode、2 convert、3 verify
    int level = 1;            // 0 fast … 4 insane
    int verify_mode = 1;      // 0 quick、1 full
    bool custom_output = false;
    std::filesystem::path output_folder;
    int overwrite = 0;        // 0 fail、1 skip、2 rename、3 overwrite
    bool recursive = true;
    int cue_encoding = 0;
    bool keep_id3v1 = false;

    std::filesystem::path last_input_folder;
    std::filesystem::path last_tag_folder;
    std::filesystem::path last_export_folder;
};

AppSettings load_settings(const AppPaths& paths);
void save_settings(const AppPaths& paths, const AppSettings& settings);

} // namespace ape_gui
