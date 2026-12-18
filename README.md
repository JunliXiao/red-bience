# 終端機動畫：Matrix 文字雨、雨、雪

在 Windows 終端機（Windows Terminal 與傳統 conhost）執行的文字動畫，有三個場景，中央有一塊系統資訊看板。

## 建置
需要 MinGW-w64 的 g++。在**專案根目錄**執行：

    build.bat

會自動收集 `src\` 底下所有 `.cpp`，輸出 `build\matrix.exe`。`info.rc` 與 `info.o` 由本機自備（不在版控裡），`info.o` 放在專案根目錄。

### macOS（Intel 已實機驗證）
需要 Xcode Command Line Tools（`xcode-select --install`）。在專案根目錄執行：

    bash build.sh
    ./build/matrix

## 按鍵
| 範圍 | 按鍵 | 作用 |
|---|---|---|
| 全域 | Enter | 中央看板開關（啟動時開啟） |
| 全域 | M | 靜音開關（音效尚未接上） |
| 全域 | A / S | 上一個 / 下一個場景（循環） |
| 全域 | Q、Esc | 離開 |
| Matrix | Space | 換配色 |
| Matrix | Z | 落下速度（循環） |
| Matrix | X | 密度（循環） |
| Rain / Snow | ← → | 風向：吹向左 / 無 / 吹向右（不循環；兩個場景共用） |
| Rain / Snow | X | 密度（循環；數量與亮度漸進變化） |

## 設計
整體設計的規則、合約與決策理由見 [docs/DESIGN.md](docs/DESIGN.md)。

## 目錄
    docs/DESIGN.md        設計規格
    build.bat / build.sh  建置（Windows / macOS）
    .github/workflows/    CI（PR 時自動執行，也可手動執行）
    visual/               畫面模組
    audio/                音效模組（include/ 介面、src/ 實作、tests/；環境音以程式合成，miniaudio 播放；`MATRIX_AUDIO=off` 可關閉）
      src/
        main.cpp          外殼：主迴圈、全域按鍵、場景切換
        core/             型別、Scene 介面、風、小工具、Renderer、InfoPanel（不依賴任何平台）
        platform/         作業系統相關（介面 platform.h，實作 platform_win32.cpp 與 platform_posix.cpp）
        scenes/           各場景（一個場景一個 .cpp）與場景清單
      tests/
        unit/             單元測試（只依賴標準函式庫）
        golden/           回歸測試：用假的 Win32 環境跑完整程式，逐位元組比對輸出
    build/                編譯輸出（根目錄的建置腳本）；測試的編譯輸出在 visual/build/

新增場景：在 `visual/src/scenes/` 加 `xxx_scene.cpp`，在 `factories.h` 與 `scenes.cpp` 各加一行。

## 測試
- Windows：`visual\tests\run_unit.bat`（單元測試，需要 g++）
- Linux / WSL / MSYS2：`bash visual/tests/run.sh`（單元測試加 ASAN/UBSAN，再加回歸）；行為有預期內的改變時，用 `bash visual/tests/run.sh --update` 更新回歸的預期輸出；音效模組：`audio\tests\run_unit.bat` 或 `bash audio/tests/run.sh`

## 音效調校
- 單獨試聽環境音（不用跑整支動畫）：`audio\scripts\build_lab.bat` 或 `bash audio/scripts/build_lab.sh`，產生 `audio/build/audio_lab`；執行中可輸入 `scene 1`、`d 0.8`、`w -1`、`mute`、`tau density 2`、`show`、`q` 等指令即時調整，指令列表見 `audio/tests/audio_lab.cpp` 開頭。
- 離線渲染成 WAV：`audio/build/render_wav`（用法在 `audio/tests/render_wav.cpp` 開頭）。
