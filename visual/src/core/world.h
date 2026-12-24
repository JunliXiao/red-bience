// 世界尺度：物理單位 → 畫面單位（Rain、Snow 共用；模型見 docs/DESIGN.md §6）。
#pragma once

// 終端機格子的高 ÷ 寬（約 2）。視覺上的角度 tanθ = 橫向速度 ÷ 落速，換成格數時橫向要乘上這個值。
constexpr float CELL_ASPECT = 2.0f;

// 最近一層：物理上 1 公尺對應畫面上幾列。
//   落速（列／秒） ÷ ROWS_PER_METER = 自然落速（公尺／秒）   例：雨 50 列／秒 ≈ 7.5 公尺／秒、雪 7 列／秒 ≈ 1 公尺／秒
//   側風風速（公尺／秒） × ROWS_PER_METER = 側風速度（列／秒）
// 遠處的層依各自的落速比例縮小（透視），所以同一陣風下每一層的雨絲／雪花運動方向一致。
constexpr float ROWS_PER_METER = 6.6667f;
