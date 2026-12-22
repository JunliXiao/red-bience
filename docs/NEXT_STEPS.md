# 後續動作

方向與規則見 [AMBIENCE_AUDIO_DEV_PLAN](AMBIENCE_AUDIO_DEV_PLAN.md)。這份文件列出要做的事、順序與驗證方式；做完的項目打勾，並寫下當時的結論。

已定案：repo 公開、音樂由使用者自備且不進版控、沒有音樂時完全無聲（方案 A）、只播一首歌。

## 順序

0. 處理已經進入公開歷史的音檔
1. 使用者自備音樂：路徑、缺檔行為、`.gitignore`、README
2. 單檔即時處理的原型（路線 B），實聽驗收
3. 正式化並清理
4. 收尾驗證
5. 改名

第 0、1 項要先做，其餘依賴它們。第 5 項如果第 0 項選「建新 repo」，就合併進去做。

---

## 0. 處理已經進入公開歷史的音檔（已完成）

- **結論（2026-12-23）**：採方案 A，在全新 clone 以 `git filter-repo --path audio/assets/red_bean --invert-paths` 洗淨歷史並更新 `.gitignore`（排除 `audio/assets/*`，保留 `README.md`），建立公開新 repo `JunliXiao/red-bience`（含簡介與 topics）並只推送 `main`。全新 clone 驗證無任何 `audio/assets` 紀錄與 `.flac` 物件，`.git` 由 29M 降為 932K。舊 repo `JunliXiao/matrix` 待確認後改私人或刪除。

**事實**

- `audio/assets/red_bean/{base,mid,high}.flac`（約 28.8 MiB）在 commit `24fa83d`，已合併進 `main`，也在 `feat/density-keys` 分支上。
- repo 是公開的，所以這三個檔案現在任何人都拿得到。清掉歷史只能**減少之後的擴散**，不能收回已經被 clone 或 fork 的副本。

**做法**

1. **先停止新增任何音檔**（立即生效，不需要等其他步驟）。
2. 用一般 commit 把檔案從目前的樹移除，並在 `.gitignore` 加入 `audio/assets/*`（保留 `audio/assets/README.md`）。這一步不能清歷史，但可以防止再被提交。
3. 改寫歷史，把 `audio/assets/red_bean` 從所有 commit 移除：

       git filter-repo --path audio/assets/red_bean --invert-paths

   （需要先安裝 `git-filter-repo`；一律在**全新的 clone** 上做，不要在日常工作的資料夾上做。）
4. 把清乾淨的歷史放到 GitHub，有兩種方式：

   | 方式 | 優點 | 缺點 |
   |---|---|---|
   | **A. 建新 repo**（建議，可以同時改名成新名稱） | 乾淨、確定 | 舊 repo 的 PR、CI 紀錄、星號、舊網址都不會跟過去；commit 與訊息保留 |
   | **B. 原 repo 強制推送** | 保留原 repo | GitHub 會在伺服器上保留每個 PR 的 `refs/pull/*`，音檔仍然取得到，要請 GitHub Support 清除；結果不確定 |

5. 舊 repo 處理：確認新 repo 沒問題後，把舊 repo 改為私人或刪除。

**驗證**

- 在新 clone 上：`git log --all -- audio/assets` 沒有輸出；`git rev-list --objects --all | grep -i flac` 沒有結果。
- 新 clone 的 `.git` 大小明顯小於舊的。
- 所有本機 clone（包含 Intel Mac）都要重新 clone；舊的分支與 hash 全部作廢。

**待你決定**：用 A 還是 B；是否接受舊 PR 與 CI 紀錄不跟過去；新的 repo 名稱（見第 5 項）。

---

## 1. 使用者自備音樂

**目標**：repo 沒有任何音樂；使用者把一首 FLAC 放進指定位置就有聲音，沒放就無聲。

- [x] 固定檔名 `audio/assets/music.flac`（也接受 `music.wav`）。
- [x] 尋找順序：執行檔旁邊的 `assets/` → 目前工作目錄下的 `audio/assets/`、`assets/`。**不再只依賴從哪個資料夾執行。**
- [x] 找不到檔案或解碼失敗：`makeAudio()` 回傳 `NullAudio`（現在是裝置照開、輸出靜音，使用者不知道原因）。
- [x] 程式結束、終端機還原之後，印一行：「沒有找到音樂，聲音已關閉。把 FLAC 放到 audio/assets/music.flac」。（執行中不顯示，因為畫面整個被動畫佔滿。）
- [x] `audio/assets/README.md`：規格（格式、取樣率、循環、為什麼不建議 MP3）、放哪裡、為什麼 repo 不附音樂。
- [x] 根目錄 `README.md` 的「音效」一節：開頭就寫「沒有附音樂；把你喜歡的歌轉成 FLAC，放到 `audio/assets/music.flac`」。
- [x] 這一步暫時沿用三軌疊加的程式；它改成讀 `music.flac` 之前，本機要自行放三軌或先沒有聲音（見第 2 項的合併工具）。

**驗證**：沒放檔案時啟動，畫面正常、沒有聲音、結束後有提示；放了檔案之後有聲音；從別的資料夾執行 `build/matrix(.exe)` 也找得到。

---

## 2. 單檔即時處理的原型（路線 B，已完成並實聽驗收通過）

- **結論（2026-12-23）**：已實作 `SpatialProcessor`（TPT State-Variable 低通、音量、Mid/Side 寬度、8-comb／4-allpass 立體聲 Freeverb），所有離線訊號單元測試（ASan/UBSan）全數通過，Intel Mac `-O3` 實測處理 10 秒 48 kHz 立體聲耗時 67.3 ms（約單核 0.67%）。實聽驗收定案預設參數：`cutoff = 600 Hz`、`lowgain = 0.70`、`width = 2.0`、`reverb = 0.60`、`room = 0.86`、`damp = 0.25`。確定走路線 B，接著進第 3 項清理。

**目標**：用一首歌，依密度連續做出「遠 → 近 → 包圍」三段，聽感通過你的驗收。

**工具**

- [x] 合併工具：把目前三軌離線相加成一個單檔，輸出到本機（不進版控），作為原型的測試曲。
- [x] 在 `audio_lab` 加入單檔模式與可即時調整的參數。

**要做的處理**

| 零件 | 作用 | 隨密度的變化 |
|---|---|---|
| 平滑掃頻的低通濾波器 | 低密度變「遠、悶」 | 截止頻率由低到高 |
| 音量 | 低密度略小聲 | 增益由小到 1 |
| 中側寬度 | 高密度更寬 | 寬度由 1 增加 |
| 立體聲殘響 | 高密度有包圍感 | 濕音比例由 0 增加 |

- 低、中、高三個錨點之間用連續內插，不是三段切換；整體再套現有的指數平滑，避免按鍵時爆音。
- 殘響與濾波器的緩衝區在建構時配置好，音訊回呼裡不配置記憶體。

**測試**（全部用程式產生的訊號，不讀檔）

- 低通：高頻正弦波在低密度的能量明顯小於中密度。
- 寬度：左右不同的訊號，高密度的左右差異大於中密度；單聲道訊號不被破壞。
- 殘響：脈衝輸入之後，高密度有拖長的尾巴，並且最後衰減為零。
- 輸出始終在 [-1, 1]，沒有 NaN；相同輸入得到相同輸出。
- 密度連續掃動時，相鄰取樣值的差不超過門檻（沒有爆音）。

**聽感驗收（只有你能判斷）**

- 低、中、高三段的差異是否明顯、且不刺耳。
- 和路線 A（三軌疊加）來回比較，是否可以接受沒有「去旋律的和弦層」。
- 殘響與寬度太多會糊，這是最可能要反覆調整的地方。

**負擔**：在你的筆電上量一下音訊執行緒的 CPU 使用，確認可以忽略。

**結論後的分支**：通過 → 做第 3 項；沒通過 → 回到路線 A，維持使用者自行拆軌的規格，並重新評估「使用者自備」這個概念能否成立。

---

## 3. 正式化並清理（已完成）

- [x] `MiniaudioAudio` 改為讀單一檔案 `music.flac`（與 `music.wav`），套上第 2 項的 `SpatialProcessor`。
- [x] 移除三軌讀取（`kStemFiles` 等）與 `audio/assets/red_bean` 相關的路徑。
- [x] 移除程式合成環境音：`AmbienceMixer`、`render_wav`、對應測試（`SpatialTuning` 已取代 `MixerTuning`）。
- [x] 更新 `docs/DESIGN.md` §12、`README.md`（目錄樹、音效一節）、建置與測試腳本。
- [x] `AudioState` 的 `scene`、`speed`、`wind` 保留不動，在介面註解寫明目前沒有使用。

**驗證**：全部單元測試通過；沒有音樂檔時行為正確；回歸測試（golden）輸出不變。

---

## 4. 收尾驗證

- [ ] macOS ARM 實機聽一次（目前只有 CI 驗證建置與單元測試）。
- [ ] 音訊裝置異常：播放中拔掉耳機、切換預設輸出裝置，確認不會當掉，也不會讓畫面卡住。
- [ ] 靜音畫面提示：決定要不要做；做的話要連同回歸測試的預期輸出一起更新。
- [ ] 回歸測試的預期雜湊（`expected.sha256`）在 Linux 上以 `bash visual/tests/run.sh --update` 重新產生。它是別的環境產生的，在 Windows 與 macOS 上本來就對不上；若決定不用 Linux，可以改成「同一台機器上前後比對」，不再依賴固定雜湊。

---

## 5. 改名

建議名稱：`red-bience`（red + ambience；「red」同時是紅豆與紅色）。已查過沒有撞名。

兩層，成本不同：

1. **GitHub repo 名稱**：如果第 0 項選「建新 repo」，就直接用新名稱建立。否則在 repo 設定改名，舊網址會自動導向；本地執行 `git remote set-url origin <新網址>`。
2. **程式裡的名稱**（另開一個 PR）：執行檔 `build/matrix(.exe)`、環境變數 `MATRIX_AUDIO`、`README.md` 與 `docs/` 的標題與描述、`.github` 設定。本機資料夾 `ascii\matrix` 要不要改名由你決定。「Matrix」場景名稱保留。

改名之後要在 GitHub 補上簡介與 topics（`ascii`、`terminal`、`ambient`），因為名稱本身看不出是終端機動畫。

---

## 待你決定

1. 第 0 項：建新 repo，還是原 repo 強制推送。
2. 第 5 項：最終名稱。
3. 第 2 項沒通過時，要走哪條路。
