# red-bience — 終端機動畫：Matrix 文字雨、雨、雪

<p align="left">
  <img src="docs/images/red-bience-text.jpeg" alt="red-bience" width="300">
</p>

在 Windows 與 macOS 的終端機執行的文字動畫：三個場景，各配環境音，中央有一塊系統資訊看板。

## 建置
需要 MinGW-w64 的 g++。在**專案根目錄**執行：

    build.bat

會自動收集 `visual\src\` 與 `audio\src\` 底下所有 `.cpp`，輸出 `build\red-bience.exe`。`info.rc` 與 `info.o` 由本機自備（不在版控裡），`info.o` 放在專案根目錄。

### macOS（Intel 已實機驗證）
需要 Xcode Command Line Tools（`xcode-select --install`）。在專案根目錄執行：

    bash build.sh
    ./build/red-bience

可帶啟動選項（`--help` 看完整列表）：`--scene <matrix|rain|snow>`、`--density <low|mid|high>`、`--mute`、`--no-panel`。

## 音效
沒有附音樂；把你喜歡的歌轉成 FLAC，放到 `audio/assets/music.flac`（也接受 `music.wav`，或放在執行檔旁邊的 `assets/`，規格見 [audio/assets/README.md](audio/assets/README.md)）。找不到音樂或沒有音效裝置時畫面照常執行、沒有聲音；設環境變數 `RED_BIENCE_AUDIO=off` 可強制關閉。

調校環境音（不用跑整支動畫）：
- `audio\scripts\build_lab.bat` 或 `bash audio/scripts/build_lab.sh`，產生 `audio/build/audio_lab`；執行中輸入指令即時調整（`d 0`、`d 0.5`、`d 1`、`cutoff 600`、`reverb 0.6`、`mute`、`q` 等，列表見 `audio/tests/audio_lab.cpp` 開頭）。

## 按鍵
| 範圍 | 按鍵 | 作用 |
|---|---|---|
| 全域 | Enter | 中央看板開關（啟動時開啟） |
| 全域 | M | 靜音開關 |
| 全域 | A / S | 上一個 / 下一個場景（循環） |
| 全域 | Z / X | 密度：減低 / 升高（到頭停住；三個場景共用，切換場景時保留） |
| 全域 | Q、Esc | 離開 |
| Matrix | Space | 換配色 |
| Matrix | C | 落下速度（循環） |
| Rain / Snow | ← → | 風向：吹向左 / 無 / 吹向右（不循環；兩個場景共用） |

## 設計
整體設計的規則、合約與決策理由見 [docs/DESIGN.md](docs/DESIGN.md)。

## 目錄
    docs/DESIGN.md        設計規格
    build.bat / build.sh  建置（Windows / macOS）
    .github/workflows/    CI（PR 時自動執行，也可手動執行）
    visual/               畫面模組
      src/
        main.cpp          外殼：主迴圈、全域按鍵、場景切換
        core/             型別、Scene 介面、風、小工具、Renderer、InfoPanel（不依賴任何平台）
        platform/         作業系統相關（介面 platform.h，實作 platform_win32.cpp 與 platform_posix.cpp）
        scenes/           各場景（一個場景一個 .cpp）與場景清單
      tests/
        unit/             單元測試（只依賴標準函式庫）
        golden/           回歸測試：用假的 Win32 環境跑完整程式，逐位元組比對輸出
    audio/                音效模組（include/ 介面、src/ 實作、assets/ 使用者自備音樂、tests/）
    build/                編譯輸出（根目錄的建置腳本）；測試的編譯輸出在 visual/build/

新增場景：在 `visual/src/scenes/` 加 `xxx_scene.cpp`，在 `factories.h` 與 `scenes.cpp` 各加一行。

## 測試
- Windows：`visual\tests\run_unit.bat`（單元測試，需要 g++）
- Linux / WSL / MSYS2：`bash visual/tests/run.sh`（單元測試加 ASAN/UBSAN，再加回歸）；行為有預期內的改變時，用 `bash visual/tests/run.sh --update` 更新回歸的預期輸出；音效模組：`audio\tests\run_unit.bat` 或 `bash audio/tests/run.sh`
