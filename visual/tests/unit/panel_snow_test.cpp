// 看板上緣積雪：形狀與上限、雪花照舊飄過、關閉看板時掉落並併入地面。
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#define private public
#include "core/wind.cpp"
#include "core/info_panel.cpp"
#include "scenes/snow_scene.cpp"
#undef private

static float sum(const std::vector<float>& v) { float s = 0; for (float r : v) s += r; return s; }
constexpr int W = 100, H = 30;

static void show(const std::vector<Cell>& g, int y0, int y1) {
    for (int y = y0; y < y1; ++y) {
        for (int x = 25; x < 75; ++x) { const auto c = g[y * W + x].glyph; std::putchar(c ? static_cast<char>(c) : ' '); }
        std::putchar('\n');
    }
}

int main() {
    const float dt = 1.0f / 15;
    const Rect open{36, 10, 64, 19};   // 看板 26 欄，上框線在第 11 列
    // 1. 一直落雪：不超過上限，兩端薄、中間高，框線以下不受影響
    for (int level = 0; level < 3; ++level) {
        std::srand(21 + level); Wind wind; Density d; d.level = level; SnowScene s(wind, d); s.resize(W, H);
        InfoPanel panel; std::vector<Cell> grid(W * H);
        for (int i = 0; i < 15 * 1200; ++i) {
            std::fill(grid.begin(), grid.end(), Cell{});
            const Rect r = panel.refresh(W, H, SysInfo{});
            s.draw(grid.data(), W, H, r); panel.draw(grid.data(), W, H);
            const std::vector<Cell> before = grid;
            s.drawOver(grid.data(), W, H);
            for (int c = r.y0 + 1; c < H; ++c) for (int x = 0; x < W; ++x) assert(grid[c * W + x] == before[c * W + x]);
            if (i == 15 * 150 || i == 15 * 1200 - 1) {
                printf("level %d, %d s: mean %.2f rows\n", level, i / 15, sum(s.panelSnow_.rows_) / 26);
                show(grid, r.y0 - 3, r.y0 + 4);
            }
            s.update(dt);
            for (float v : s.panelSnow_.rows_) assert(v >= 0.0f && v <= PANEL_SNOW_MAX_ROWS);
        }
        const auto& v = s.panelSnow_.rows_;
        assert(v.size() == 26 && v[13] > 1.0f && v[0] < 0.7f && v[25] < 0.7f);
        const auto mid = std::minmax_element(v.begin() + 6, v.end() - 6);
        assert(*mid.second - *mid.first > 0.3f);   // 積滿後頂端仍有起伏
    }
    // 2. 雪花的位置和沒有看板時完全相同；看板開著也不消耗亂數
    {
        Wind wind; Density d;
        std::srand(5); SnowScene a(wind, d); a.resize(W, H); std::vector<Cell> g(W * H);
        for (int i = 0; i < 600; ++i) { a.draw(g.data(), W, H, open); a.update(dt); }
        const int ra = std::rand();
        std::srand(5); SnowScene b(wind, d); b.resize(W, H);
        for (int i = 0; i < 600; ++i) { b.draw(g.data(), W, H, Rect{}); b.update(dt); }
        assert(std::rand() == ra);
        for (int l = 0; l < 3; ++l) for (size_t i = 0; i < a.layers_[l].size(); ++i) assert(a.layers_[l][i].y == b.layers_[l][i].y);
    }
    // 3. 關閉看板：總量併入地面，約 1 秒落完；重新打開從零開始
    {
        std::srand(8); SnowGround ground; ground.resize(W, H, 0.0f); PanelSnow p; p.setPanel(open);
        for (float& r : p.rows_) r = 1.8f;
        for (int i = 0; i < 300; ++i) p.update(dt, ground, W, H);
        const float before = sum(p.rows_);
        p.setPanel(Rect{});
        assert(p.rows_.empty() && p.pieces().size() == 26);
        int frames = 0;
        while (!p.pieces().empty()) { p.setPanel(Rect{}); p.update(dt, ground, W, H); assert(++frames < 100); }
        printf("fall: %.2f s, %.2f -> %.2f rows\n", frames * dt, before, sum(ground.rows_));
        assert(frames * dt > 0.7f && frames * dt < 2.0f && std::fabs(sum(ground.rows_) - before) < 0.01f);
        p.setPanel(open); assert(p.rows_.size() == 26 && sum(p.rows_) == 0.0f);
    }
    // 4. 縮放視窗會清空（不會掉落）；視窗太矮不積雪；極端的視窗大小、掉落途中重開看板都不出錯
    {
        std::srand(9); Wind wind; Density d; d.level = 2; SnowScene s(wind, d);
        for (int ww : {0, 1, 5, 20, 27, 120}) for (int hh : {0, 1, 8, 15, 16, 40}) {
            s.resize(ww, hh); assert(s.panelSnow_.rows_.empty() && s.panelSnow_.pieces().empty());
            InfoPanel panel; std::vector<Cell> g(static_cast<size_t>(ww) * hh + 1);
            for (int i = 0; i < 900; ++i) {
                if (i % 200 == 199 || i % 200 == 5) panel.toggle();
                s.draw(g.data(), ww, hh, panel.refresh(ww, hh, SysInfo{})); s.drawOver(g.data(), ww, hh); s.update(dt);
                if (hh < GROUND_MIN_WINDOW_ROWS) assert(sum(s.panelSnow_.rows_) == 0.0f);
            }
        }
    }
    // 5. 掉落的樣子
    {
        std::srand(4); Wind wind; Density d; d.level = 1; SnowScene s(wind, d); s.resize(W, H);
        std::vector<Cell> g(W * H);
        for (auto& l : s.layers_) l.clear();
        s.draw(g.data(), W, H, open);
        for (float& r : s.panelSnow_.rows_) r = 1.9f;
        for (int i = 0; i < 200; ++i) s.panelSnow_.update(dt, s.ground_, W, H);
        for (int i = 0; i < 24; ++i) {
            std::fill(g.begin(), g.end(), Cell{}); s.draw(g.data(), W, H, Rect{});
            if (i % 5 == 4) { printf("--- frame %d\n", i); show(g, 8, H); }
            s.panelSnow_.update(dt, s.ground_, W, H); s.ground_.update(dt);
        }
    }
    puts("PanelSnow: all asserts passed");
}
