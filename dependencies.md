# 相依元件與授權紀錄

隨 APE Studio 發布（Portable ZIP、MSI）的第三方元件。完整條文由 `tools\package\collect-licenses.ps1` 收集到發布資料夾的 `THIRD_PARTY_NOTICES.txt` 與 `licenses\`；MSI 安裝後同樣放在安裝目錄。

開發中的相依變更與驗收請見 [2026-12-13 相依套件更新報告](docs/dependency-update-2026-12-13.md)。

| 元件 | 版本 | 授權 | 隨附形式 | 發布中的授權檔 |
|---|---|---|---|---|
| APE Studio（自有程式碼） | 見 `CMakeLists.txt` | MIT | — | `LICENSE` |
| Monkey's Audio SDK | 13.61（`third_party\MAC_SDK`，採用官方原始碼） | BSD-3-Clause（Monkey's Audio License Agreement） | 靜態連結進兩個 EXE | `licenses\monkeys-audio\License.txt`（SDK 隨附 `License.txt` 原樣複製） |
| Slint | 1.19.1 | 採 Royalty-free Desktop, Mobile, and Web Applications License 2.0 | `slint_cpp.dll` | `licenses\slint\LICENSE.md`、`licenses\slint\LicenseRef-Slint-Royalty-free-2.0.md`（取自 Slint 原始碼 v1.19.1） |
| Skia（rust-skia skia-bindings） | 0.157.0 | BSD-3-Clause，另含 zlib、libpng 等 | 編進 `slint_cpp.dll` | `licenses\skia\` |
| Rust 套件（Slint 的相依） | 見 [`third_party/slint/Cargo.lock`](third_party/slint/Cargo.lock)，隨附範圍依 `cargo tree` | 各自授權（MIT、Apache-2.0 等） | 編進 `slint_cpp.dll` | `licenses\rust\`、`licenses\spdx\` |
| Microsoft Visual C++ Runtime | 依建置機的 VC145.CRT | Visual Studio 2026 Distributable Code | app-local DLL | `THIRD_PARTY_NOTICES.txt` 第 5 節（依據與防禦性宣告） |
| WiX Toolset | 7.0.1 | MS-RL | 只用於 MSI 安裝精靈 | `licenses\wix\MS-RL.txt` |

## Slint：隨附 `slint_cpp.dll` 的官方確認

Royalty-free License 2.0 第 3 條不允許散布「公開 Slint API」的應用程式。`slint_cpp.dll` 會匯出 Slint 的 C 介面，因此在 Slint 官方 GitHub Discussions 詢問：

- 問題：https://github.com/slint-ui/slint/discussions/15247
- 回覆（2026-11-30，Slint maintainer ogoffart，標為採納答案）：https://github.com/slint-ui/slint/discussions/15247#discussioncomment-20034635
- 內容：隨程式散布 `slint_cpp.dll` 沒有問題，是散布應用程式的正常方式，本身不視為公開 API（"shipping slint_cpp.dll is fine and is the normal way to distribute an application … and is not considered in itself as exposing the APIs"）。

前提：APE Studio 沒有以 Slint 為基礎的外掛、腳本或 SDK，也不說明或支援其他程式使用這個 DLL；「關於」頁以 `AboutSlint` 元件標示（第 2(a) 條）。之後若加入這類對外介面，要重新評估。

## 已知未修補的通報

- `curve25519-dalek` 4.1.3（RUSTSEC-2026-0620）仍在 Slint 上游工作區鎖定檔中，由 `spake2` 引入。Windows 版 GUI 和 `slint-compiler` 的建置相依圖未使用此套件。
- `url` 2.5.9 與 `serde_json` 1.0.157 已修補本次盤點所列的相關通報。0.1.1 發布時的掃描仍保留在 `docs\release-verification.md`。
