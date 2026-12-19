# **matrix / ambience 場景氣氛與動態音效開發計畫**

本計畫採用**單一 Repository 內分模組開發、外層整合建置**的架構，維持「畫面場景與背景音樂綁定」**、**「專注場景氣氛而非通用播放器」的定位：讓畫面模組與音效模組各自擁有獨立的 src/、tests/、scripts/ 與空音訊容錯，先各自獨立開發與調校，再透過外層建置腳本整合成單一可執行檔。

## **單一 Repo 目錄與模組切分藍圖**

```text
matrix/ (或 ambience/)  
├── build.bat / build.sh     \# 根目錄整合建置腳本（自動收集 visual/src 與 audio/src，產出單一執行檔）  
├── assets/                  \# 各場景循環音軌素材（例如 Matrix / Rain / Snow 的 WAV stems）  
├── visual/                  \# 場景動畫與終端機主程式模組  
│   ├── src/  
│   ├── tests/  
│   └── scripts/  
└── audio/                   \# 環境音效 library 與 CLI 試聽工具模組  
    ├── include/             \# 對外暴露的精簡混音介面（隱藏 miniaudio）  
    ├── src/                 \# miniaudio 實作與平滑音量／pan 邏輯  
    ├── tests/               \# audio\_lab.cpp 與試聽／測試程式  
    └── scripts/             \# 獨立建置 audio\_lab 的腳本
```

## **階段一：主程式架構設計與解耦（visual 模組與空音訊容錯）**

* **守住核心與外殼邊界**  
  * 讓 visual/src/ 的核心模擬與各場景維持純粹，不引入 miniaudio 或音訊 API 細節。  
  * 由主迴圈或外殼在每幀推進狀態後，組裝輕量狀態快照（例如 AudioParams：目前場景、密度、風向、落速、靜音）再交給音效介面。  
* **維持場景與音樂綁定**  
  * 切換 Matrix、Rain、Snow 場景時，對應的氣氛音軌同步切換，不額外建立獨立於畫面的切歌狀態機。  
* **提供空的音訊類別（Null / No-op）**  
  * 在 visual 開發與測試階段，可使用空音訊實作（或音訊初始化失敗時的 no-op 路徑），讓畫面與互動邏輯在無音效裝置或未接音訊時也能完整編譯與執行。  
* **定位與命名收斂（視需要）**  
  * 若決定向環境氣氛（ambience）定位收斂，可同步規劃專案或模組命名，但初期仍以模組邊界清晰為優先。

## **階段二：音樂與環境音軌製作（GarageBand on macOS Intel）**

* **依場景拆成可同步循環的音軌（Stem）**  
  * **Rain**：基礎雨聲、細密雨幕層、風聲層（可配合左右聲道平衡 pan 與密度變化）。  
  * **Snow**：主旋律／和弦底層、高音或鈴聲點綴層。  
  * **Matrix**：電子底層／pad 與節奏或琶音層（可配合落速與密度調整層次）。  
* **統一匯出規格與循環接縫**  
  * 優先匯出無損 **WAV** 格式（例如 44.1kHz 或 48kHz、16-bit 或 24-bit），減少重複循環時的音質耗損。  
  * 同一場景的各條 stem 保持**相同長度與起點**，並確認首尾循環（loop）銜接自然、不易出現明顯斷點或爆音。

## **階段三：獨立環境音效模組與 audio\_lab 開發、測試**

* **在 audio/ 內建立薄抽象層與 miniaudio 實作**  
  * audio/include/ 暴露精簡介面與狀態結構；audio/src/ 封裝 miniaudio 載入、循環播放與指數平滑（volTau、panTau）。  
* **在 audio/tests/ 與 audio/scripts/ 建立獨立試聽工作流**  
  * 透過 audio/scripts/ 單獨編譯 audio\_lab，改音效或調參數時不需編譯整支場景動畫。  
  * 支援以 CLI arguments 傳入音軌、密度、風向、落速與平滑常數，並可搭配獨立輸入執行緒在執行中即時調整與聽感驗收。  
* **調校平滑曲線與映射手感**  
  * 反覆驗證各 stem 在密度變化、風向左右移動與場景切換時的音量與 pan 過渡是否自然、不刺耳。

## **階段四：外層整合建置與單一執行檔聯測**

* **在主迴圈接上音效更新**  
  * 於 visual/src/ 主迴圈推進 dt、wind 與場景狀態後，組裝 AudioParams 呼叫音效模組的 update(dt, params)。  
* **透過根目錄的建置腳本整併編譯**  
  * 根目錄的 build.bat／build.sh 收集 visual/src/ 與 audio/src/ 的原始碼（排除 audio/tests/ 的測試主程式），帶入對應 include 路徑與編譯旗標，產出單一執行檔並同步 assets/ 音軌進行完整聯測。  
* **後續跨平台延伸**  
  * 待目標平台流程與聽感穩定後，再沿用相同模組邊界與建置思路延伸至其他環境。

## **執行狀況與問題（截至 2026-12-18）**

整體上大致按計畫走完，差異集中在三處：音軌改用程式合成（取代階段二的 GarageBand 製作）、不另建外層 scripts/、以及 visual 模組內沒有獨立的 scripts/。以下記錄各階段實際做了什麼、和計畫的出入，以及還沒解決的事。

### 各階段實際狀況

* **階段一（解耦與空音訊容錯）：完成**
  * `src/` 與 `tests/` 搬進 `visual/`（PR #3），場景新增 `ambience()`（密度、快慢，0 ~ 1）與 `AudioParams` 快照，`M` 鍵靜音。
  * `audio/` 模組骨架與 `NullAudio`（PR #4）；`makeAudio()` 保證不回傳 nullptr，裝置開不起來時退回 `NullAudio`，環境變數 `MATRIX_AUDIO=off` 可強制靜音。
  * 橋接測試（PR #5）：`toAudioState()` 逐欄位核對，並以記錄呼叫的假 `IAudio` 驗證主迴圈每幀交出的狀態。音效模組不認識 `visual/`，`AudioParams`（視覺端）與 `AudioState`（音效端）各自定義，由外殼轉換。
* **階段二（音軌製作）：改為程式合成，未製作音檔**
  * 目前沒有現成且授權乾淨的素材，所以先用程式合成的暫代音把整條管線跑通：Matrix 是低沉和弦加隨機琶音，Rain 是雨幕、雨滴與隨風向左右移動的風聲，Snow 是和弦加稀疏鈴聲。
  * `assets/` 目錄因此**尚未建立**。
  * 合成邏輯目前直接寫在 `AmbienceMixer` 裡，沒有可替換的「音軌來源」介面；miniaudio 也以 `MA_NO_DECODING` 關掉了解碼。若之後要換成 GarageBand 匯出的 WAV stem，需要補上音軌來源介面、開啟解碼、處理循環接縫。
* **階段三（`audio/` 模組與 `audio_lab`）：完成**
  * `AmbienceMixer`（`audio/src/ambience_mixer.*`）是純 DSP、不碰裝置，可離線渲染與單元測試；密度、快慢、風、場景切換、靜音都用指數平滑（`MixerTuning`，即計畫中的 volTau／panTau），輸出以 tanh 軟限幅在 [-1, 1]；啟動時從靜音淡入。
  * `MiniaudioAudio` 把混音器接到播放裝置：主迴圈只寫原子變數，音訊執行緒讀取後混音，不加鎖。
  * `audio_lab`（`audio/tests/audio_lab.cpp`）支援 CLI 參數，執行中可即時輸入指令調整場景、密度、風向與各個 tau；另有 `render_wav` 離線渲染成 WAV 試聽。獨立建置腳本在 `audio/scripts/`。
  * 與計畫的出入：miniaudio 單檔標頭放在 `audio/third_party/miniaudio/`（約 4 MB，直接放進 repo，離線與 CI 都不需要額外下載）；`audio/include/` 目前只有 `audio.h`；`visual/scripts/` 沒有建立。
* **階段四（整合與聯測）：完成，Windows 已實機驗證**
  * 主迴圈每幀組出 `AudioParams` 並呼叫音效模組的 `update`；有聲音、啟動淡入、切換場景淡入淡出，都符合預期。
  * **取消外層 `scripts/`**：整併編譯沿用根目錄的 `build.bat`／`build.sh`，兩者本來就會自動收集 `visual/src/` 與 `audio/src/` 的 `.cpp`（macOS 另外連結 CoreAudio 等 frameworks），多一層外層腳本沒有好處。
  * 回歸測試（golden）改用 `visual/tests/golden/audio_stub.cpp`，永遠回傳 `NullAudio`，所以測試不會發出聲音，輸出雜湊與改動前完全一致。
  * CI 在三個平台跑音效單元測試（含 macOS 的 ASan／UBSan）並編譯 `audio_lab`。

### 已知問題與待辦

1. **聽感調校（最主要的剩餘工作）**：雨滴刺耳（脈衝的高頻成分太重，濾波不足）；整體偏小聲（RMS 約 0.02 ~ 0.04，預設 master 0.5）；風聲偏弱（風向 pan 的左右比約 1.4 倍）。建議另開分支，用 `audio_lab` 邊聽邊調。
2. **macOS 實機聲音尚未驗證**：CI 只證明編得過、沒有裝置時不會當掉，沒有證明 Intel Mac 真的出聲；ARM Mac 同理（優先度較低）。
3. **靜音沒有畫面提示**：按 `M` 後看不出是否靜音。顯示在看板上會改變回歸測試的輸出，需要連同預期輸出一起更新。
4. **音軌來源尚未抽象**：見階段二；只有在決定改用錄製或製作的音檔時才需要處理。
5. **音訊裝置異常行為未測**：例如播放中拔掉耳機、系統切換預設輸出裝置，目前沒有驗證過。
6. **`assets/` 與 `visual/scripts/` 尚未建立**：前者等有音檔需求再建，後者目前沒有需求。

### 專案名稱

專案已不只是 Matrix 一個場景，而是 Matrix、Rain、Snow 加環境音，「matrix」這個 repo 名稱不再準確。處理分兩層：

* **GitHub repo 改名**：成本低，GitHub 會自動把舊網址導到新網址、CI 不受影響；本地只需 `git remote set-url origin <新網址>`。
* **程式內的名稱**：`build/matrix(.exe)`、環境變數 `MATRIX_AUDIO`、文件描述、本機資料夾路徑等，等 repo 名稱確定後，另開一個 PR 一次處理。
* 名稱尚未決定。方向是涵蓋「終端機、ASCII、氣氛」但不綁定單一場景（例如 `ascii-ambience`、`term-ambience`、`ascii-weather`）；「Matrix」保留在場景名稱裡。

## **實驗與方向收斂（2026-12-20）**

### 本次實機驗證與三軌疊加實驗

* **macOS Intel 實機出聲驗證完成**：`audio_lab` 與 `build/matrix` 皆已實機驗證正常播放。
* **開啟解碼與三軌同步疊加原型**：移除 `MA_NO_DECODING`，在 `MiniaudioAudio` 改為讀取 `audio/assets/red_bean/{base,mid,high}.flac`（48 kHz 16-bit 無損 FLAC，共 ~28.8 MiB）同步循環播放，依 `density`（0 → 0.5 → 1）平滑淡入 `mid` 與 `high`；檔案缺失時直接靜音、不退回合成音。
* **聽感結論**：
  * **風向不套在背景音樂上**：將立體聲音樂左右 pan 聽感不自然，風向只適合反映在純環境音效層（雨聲、風聲）。
  * **高密度層不應跟著主旋律打架**：以去旋律的寬立體聲和弦長音＋穩定相位的低音墊底，搭配 `base` 的溫潤低通感，整體耐聽度與過渡手感已通過實聽驗證。

### 後續核心方向：以「空間感與遠近」區分密度（即時 DSP）

就本專案「背景氣氛陪伴（ambience）」的原意而言，與其為每一首歌手動拆軌或重編多套配器，**「遠近與空間包圍感」**是更貼合、也更具擴充性的密度維度：

* **低密度（遠景／退到背景）**：聲音退遠、溫潤柔化（低通濾波＋略收音量），存在感低、不干擾專注。
* **中密度（近景／自然原音）**：清晰、直達的原曲音色。
* **高密度（包圍／沉浸展開）**：原音之外推開寬廣的立體聲空間與殘響，營造被氣氛包圍的沉浸感。

**對應技術路線（待下次推進）**：

1. **單檔＋即時 C++ DSP 空間引擎**：每個場景只需準備**單一音檔**，在音訊端以即時濾波器（平滑掃頻的 State-Variable Lowpass）搭配輕量演算法立體聲殘響（如 FDN／Freeverb）與聲場寬度控制，直接把單一音軌依 `density` 連續過渡出三段空間感，大幅降低素材製作門檻與 repo 體積。
2. **解耦磁碟 I/O 與音訊執行緒（若多軌／長檔需求增加）**：將解碼與讀檔移到背景執行緒，透過 Lock-free SPSC Ring Buffer 餵給 `dataCallback`，避免系統 I/O 抖動觸發實時死線超時（buffer underrun）。
3. **資料驅動設定**：場景對應的音檔與參數可改由外部設定載入，替換曲目不必重新編譯。
