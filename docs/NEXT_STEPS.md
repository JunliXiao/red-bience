# 後續待辦

目前主要功能與音效改版皆已告一段落；這裡只保留尚未驗證的項目與瑣碎細節。

- [ ] **macOS ARM 實機試聽**：目前只有 CI 驗證建置與單元測試，尚未在 Apple Silicon 上實機聽過。
- [ ] **音訊裝置異常行為**：播放中拔掉耳機、切換預設輸出裝置時，確認不會當掉，也不會讓畫面卡住。
- [ ] **靜音畫面提示**：決定要不要在畫面上顯示靜音狀態；若顯示在看板上，需要連同回歸測試的預期輸出一起更新。
- [ ] **更新回歸的預期雜湊**：需要在 Linux 上跑一次 `bash visual/tests/run.sh --update`，在那之前回歸測試會回報不一致。因下雨調整而改變：`rain-*`、`scene-cycling`、`panel-toggle`；還沒有值：`density-shared`、`rain-gust`、`snow-gust`。其餘 8 個（`matrix-*` 四個、`snow-calm`、`snow-wind`、`snow-density`、`extended-keys`）不應變動。
- [ ] **回歸測試預期雜湊**：`visual/tests/golden/expected.sha256` 是在 Linux 上產生的（Windows / macOS 的 `rand()` 不同）；若後續只在 Linux 跑，記得用 `bash visual/tests/run.sh --update` 更新，否則可考慮改成同一台機器上前後比對。
