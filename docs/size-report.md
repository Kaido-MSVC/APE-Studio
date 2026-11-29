# 容量比較報告（0.1.0）

量測日期：2026-11-29。規格第 3 節與第 9 節「容量比較報告」。數字都是實際檔案大小（位元組）。

建置環境：MSVC 19.52（工具集 14.52）、CMake 4.5.0、Ninja 1.13.2、Rust 1.100.1、Slint 1.19.1、Monkey's Audio SDK 13.50、WiX 7.0.1。

## 1. 正式建置（官方標準配置 + Skia）

Slint 功能：官方預設全部保留（interpreter、testing、system-tray、software 渲染器、femtovg），另外啟用 Skia（規格第 3 節的唯一例外）。

### 1.1 發布資料夾的檔案

| 檔案 | 大小 | 說明 |
|---|---:|---|
| `slint_cpp.dll` | 30,941,184 | Slint 執行期（含 Skia、femtovg、interpreter 等） |
| `ape-studio.exe` | 2,343,424 | GUI（含 ape-core、MACLib、Slint 產生的 UI 程式碼、三語系翻譯、圖示） |
| `ape-studio-cli.exe` | 1,121,280 | CLI（`/MT` 靜態連結 CRT，不需要 VC++ Runtime） |
| `msvcp140.dll` | 652,136 | VC++ Runtime（app-local） |
| `vcruntime140.dll` | 176,488 | VC++ Runtime |
| `msvcp140_atomic_wait.dll` | 58,736 | VC++ Runtime（`std::atomic::wait`／`std::jthread` 等使用） |
| `vcruntime140_1.dll` | 50,544 | VC++ Runtime |
| `licenses/`（458 個檔案） | 2,258,453 | 原廠授權檔（Rust 套件 270 個、Skia 與其第三方程式庫、Slint、Monkey's Audio、WiX、SPDX 條文） |
| `THIRD_PARTY_NOTICES.txt` | 49,731 | 第三方授權聲明 |
| `docs/cli.md`、`README.md`、`CHANGELOG.md`、`LICENSE` | 25,744 | 文件 |
| **合計（470 個檔案）** | **37,677,720** | |

- 執行檔與 DLL（不含 VC++ Runtime）：34,405,888，其中 `slint_cpp.dll` 占 **89.9%**。
- VC++ Runtime DLL（4 個）：**937,904**，占發布資料夾的 2.5%。
- 授權與文件：2,333,928，占 6.2%。

### 1.2 發布檔

| 發布檔 | 大小 | 壓縮比例（對發布資料夾） |
|---|---:|---:|
| `APE-Studio-0.1.0-win-x64.zip`（Portable） | 17,019,753 | 45.2% |
| `APE-Studio-0.1.0-win-x64-zh-TW.msi` | 12,811,375 | 34.0% |
| `APE-Studio-0.1.0-win-x64-en-US.msi` | 12,814,330 | 34.0% |
| `APE-Studio-0.1.0-win-x64-ja-JP.msi` | 12,815,186 | 34.0% |

MSI 內嵌 cabinet 採 WiX 的 `CompressionLevel="high"`（LZX），比 ZIP（Deflate）小約 4.2 MB；三種語言只差在安裝精靈的文字。

### 1.3 與原型量測的差異

| 檔案 | 原型 | 0.1.0 | 差異 |
|---|---:|---:|---:|
| `slint_cpp.dll` | 30,941,184 | 30,941,184 | 0（同一份 Slint 與功能組合） |
| `ape-studio.exe` | 2,236,928 | 2,343,424 | +106,496（標籤轉換、版本資源與圖示） |
| `ape-studio-cli.exe` | 1,029,632 | 1,121,280 | +91,648（ID3v2／LIST INFO 解析、翻譯表） |

原型基準中 `slint_cpp.dll` 約占 Release 資料夾（不含 VC++ Runtime）的 97%；當時的 Release 資料夾只有 GUI 與 `slint_cpp.dll`。0.1.0 計入 CLI 後為 89.9%。

## 2. 裁減建置（只量容量，不發布）

以 `CMakePresets.json` 的 `size-trim1`、`size-trim2` 建置（`pwsh -File tools\build-size-trim.ps1`），沿用正式建置的 Slint 原始碼、Cargo.lock 與 Skia 預建檔。**裁減建置未發布，也未經完整功能測試**；只確認可以建置並連結出 `ape-studio.exe`。

| 組別 | 關閉的 Slint 功能 |
|---|---|
| 裁減 1 | `SLINT_FEATURE_INTERPRETER`、`SLINT_FEATURE_TESTING`、`SLINT_FEATURE_SYSTEM_TRAY`、`SLINT_FEATURE_RENDERER_SOFTWARE` |
| 裁減 2 | 裁減 1 再關閉 `SLINT_FEATURE_RENDERER_FEMTOVG`（失去 femtovg 備援渲染器） |

| 項目 | 正式建置 | 裁減 1 | 裁減 2 |
|---|---:|---:|---:|
| `slint_cpp.dll` | 30,941,184 | 22,937,600（−8,003,584，−25.9%） | 21,806,592（−9,134,592，−29.5%） |
| 發布資料夾 | 37,677,720 | 29,674,136 | 28,543,128 |
| Portable ZIP | 17,019,753 | 13,798,764（−3,220,989，−18.9%） | 13,282,814（−3,736,939，−22.0%） |

- `ape-studio.exe` 三組相同（2,343,424），差異全部來自 `slint_cpp.dll`。
- 裁減建置的發布資料夾與 ZIP 是以正式建置的發布資料夾替換 `slint_cpp.dll` 與 `ape-studio.exe` 後量測；授權文件仍是正式建置的內容（裁減後實際連結的 Rust 套件較少，正式發布時須重新產生）。
- 0.1.0 依規格維持正式建置：femtovg 是 Skia 無法使用時的備援（規格 6.1.2），不能關閉；interpreter 等功能的取捨列入後續評估。

## 3. 與 FLAC Studio 的參考比較

FLAC Studio 0.1.2（`D:\projects\FLAC-Studio\out\FLAC-Studio-0.1.2\`）：

| 項目 | APE Studio 0.1.0 | FLAC Studio 0.1.2 |
|---|---:|---:|
| Portable ZIP | 17,019,753 | 13,555,061 |
| MSI | 12,811,375～12,815,186（三種語言各一個） | 11,042,816（一個 MSI，內嵌語言轉換） |
| 解壓後合計 | 37,677,720（470 個檔案） | 36,483,044（107 個檔案） |
| 主要執行期 | `slint_cpp.dll` 30.9 MB | `Qt6Core.dll` 10.5 MB、`Qt6Gui.dll` 9.8 MB、`Qt6Widgets.dll` 6.5 MB 等 |
| VC++ Runtime | 隨程式附上（0.94 MB） | 不附，需另外安裝 VC++ 可轉散發套件 |

**兩者的核心與功能範圍不同，數字只能作為參考，不代表框架優劣：**

- 編解碼核心：APE Studio 使用 Monkey's Audio SDK 13.50；FLAC Studio 使用 libFLAC（另有 TagLib 等）。
- GUI 框架：APE Studio 為 Slint 1.19.1（Rust 執行期，含 Skia 渲染器與 femtovg 備援）；FLAC Studio 為 Qt 6.12.1 Widgets。
- 功能：APE Studio 有 APE 編碼、解碼、轉換、驗證、APEv2 標籤編輯、封面、Cuesheet、ID3v2 匯入、毛玻璃／Mica 透明效果；FLAC Studio 有 FLAC／WAV／AIFF 轉檔、逐樣本驗證、壓縮比較等。
- 封裝：APE Studio 附 VC++ Runtime 與完整原廠授權檔（458 個檔案，2.26 MB）；FLAC Studio 不附 VC++ Runtime。
