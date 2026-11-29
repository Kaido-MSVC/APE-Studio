# 變更紀錄

格式參考 [Keep a Changelog](https://keepachangelog.com/zh-TW/1.1.0/)，版本號採用 [語意化版本](https://semver.org/lang/zh-TW/)。

## [0.1.0] - 未發布（發布候選）

第一個版本。Windows 11 x64，GUI（Slint）與命令列工具（ape-studio-cli）共用同一個核心（ape-core，Monkey's Audio SDK 13.50）。

### 新增

- **編碼、解碼、轉換、驗證**：支援 SDK 的五種壓縮等級；WAV、RF64、AIFF、W64 實測，SND、CAF 依 SDK 支援；解碼逐位元組還原原始檔；快速（MD5）與完整驗證。輸出先寫入暫存檔，完成後才改名，取消或失敗時不留下不完整的檔案。
- **批次處理**：同時處理多個檔案（平行數 × 執行緒數不超過邏輯處理器數）、個別與整體進度、取消、重複項目略過、四種覆寫政策（停止並回報、略過、自動加上編號、覆寫）。
- **APEv2 標籤**：讀寫、多值、自訂欄位、Unicode；封面（front／back）設定與匯出；Cuesheet 匯入匯出（自動判斷編碼，匯出 UTF-8 含 BOM）；讀取 APEv1 與 ID3v1（寫入時預設移除 ID3v1，可保留）；APL 讀取。
- **encode 時的標籤轉換**：WAV／AIFF 內的 ID3v2.3／2.4（沒有時用 LIST INFO）轉成 APEv2 標籤，可關閉（`--no-import-tags`、GUI 設定）。
- **安全檢查**：標籤大小超出檔案或與音訊重疊時拒絕處理（避免 SDK 截到音訊或無限迴圈）；APL 的 `Image File=` 長度與 UNC 路徑檢查；ID3v2 視為不可信輸入，檢查所有長度並設定上限。詳見 `docs/sdk-issues.md`。
- **GUI**：工作佇列、標籤編輯器、音訊資訊、設定、關於（含 Made with Slint 標示）；拖放加入檔案；淺色／深色／跟隨系統；透明效果三擇一（毛玻璃、系統 Mica、關閉）；Skia 渲染器，無法使用時自動改用 femtovg。
- **三種語言**：繁體中文、English、日本語，GUI 可在執行中切換，CLI 以 `--lang` 指定。
- **CLI**：`encode`、`decode`、`convert`、`verify`、`info`、`tag`，可輸出 JSON。說明見 `docs/cli.md`。
- **發布**：Portable ZIP 與 MSI（繁體中文、英文、日文三種安裝精靈），VC++ Runtime 與程式放在同一個資料夾，不需另外安裝。

### 已知限制

- 標籤損毀時只拒絕處理，救援模式列入後續版本。
- 由 CUE 產生 APL 延到 0.2.0。
- 安裝檔與執行檔未經數位簽章。
