# Slint 授權詢問

**狀態：已於 2026-11-30 在 Slint 官方 GitHub Discussions 詢問，等候回覆。**
https://github.com/slint-ui/slint/discussions/15247

改在 GitHub Discussions 公開詢問，**不寄信**。下方原本為信件準備的草稿保留作為詢問內容的紀錄（實際貼出的文字以 Discussions 上的為準）。

收到回覆後：把結論記入規格 11.1 與 `tools\package\collect-licenses.ps1` 產生的 THIRD_PARTY_NOTICES.txt（Slint 段落），再重新封裝。目前 `dist\` 的發布檔是詢問前封裝的，其中的 THIRD_PARTY_NOTICES.txt 仍是「預計在公開發布前詢問」的舊說明，重新封裝時會更新。

## 原信件草稿（未寄出）

---

**Subject:** Royalty-free License 2.0: shipping slint_cpp.dll with a C++ desktop application

Hello Slint team,

I am preparing the first public release of APE Studio, a free, open-source (MIT-licensed) Windows desktop application for encoding, decoding, verifying and tagging Monkey's Audio (APE) files. Its user interface is built with Slint 1.19.1 through the C++ API, and I intend to distribute it under the Slint Royalty-free Desktop, Mobile, and Web Applications License, version 2.0. Before publishing, I would like to confirm that my distribution complies with section 3 of that license.

**How Slint is used and distributed**

- Slint is built from the official source (tag v1.19.1) with CMake FetchContent. The application links against the Slint C++ runtime library, slint_cpp.dll.
- Following the C++ Getting Started page ("On Windows, copy the Slint DLL next to the application binary so that it's found.", which uses the same TARGET_RUNTIME_DLLS copy step as my build) and the Windows Packaging guide ("Put slint_cpp.dll next to the executable in the package layout."), slint_cpp.dll is shipped in the application folder next to ape-studio.exe.
- The DLL is distributed only as part of the application, inside a portable ZIP and an MSI installer. It is never offered on its own.
- The About page of the application displays the AboutSlint widget, as described in section 2(a).

**What the application does not do**

- It has no plugin, scripting, extension or SDK interface built on Slint, and it does not document or support the use of slint_cpp.dll by other programs.
- The only Slint code in the product is the application's own user interface.

**My question**

Section 3 says that the license "does not permit the distribution of Application that exposes the APIs, in part or in total, of the Software." Because slint_cpp.dll is a separate DLL, it technically exports Slint's C interface. Is shipping slint_cpp.dll next to the executable in this way, as your documentation describes for C++ applications, compatible with section 3 of the Royalty-free License 2.0? If you recommend a different approach (for example a different way of linking or deploying), I would be glad to follow it.

Thank you for your time and for making Slint available under a royalty-free license.

Best regards,
[Your name]
Kaido-MSVC, maintainer of APE Studio
[Project URL, if public]
[Contact e-mail address]

---

## 引用來源（Slint 1.19.1 官方文件，2026-11-30 查詢）

- Windows Packaging：https://docs.slint.dev/docs/slint/guide/platforms/desktop/packaging/windows/ （「Put `slint_cpp.dll` next to the executable in the package layout.」）
- C++ Getting Started：https://docs.slint.dev/docs/cpp/getting-started/ （「On Windows, copy the Slint DLL next to the application binary so that it's found.」）
- 授權條文：Slint 1.19.1 原始碼 `LICENSES/LicenseRef-Slint-Royalty-free-2.0.md`（發布檔內 `licenses/slint/`）
