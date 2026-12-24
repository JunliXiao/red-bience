// Rain 雨場景。參數與類別都在本檔，對外只有工廠函式 makeRainScene()（見 docs/DESIGN.md §4、§7）。
#include "scenes/factories.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/scene.h"
#include "core/types.h"
#include "core/population.h"
#include "core/util.h"
#include "core/wind.h"
#include "core/world.h"
#include "scenes/rain_splash.h"

namespace {

// ---- 可調參數 ----
// 景深層由遠到近；層數由第一個陣列的長度決定，所有「每層一個值」的陣列長度須一致（見 docs/DESIGN.md §7）。
constexpr float RAIN_FALL_SPEED[]  = {22.0f, 35.0f, 50.0f};  // 落下速度（列／秒），固定不可調；最近一層 ÷ ROWS_PER_METER = 自然落速（約 7.5 公尺／秒）
constexpr int   RAIN_STREAK_LEN[]  = {2, 3, 5};              // 雨絲長度（列）；建議不小於「每幀位移」= 速度 / FPS
constexpr int   RAIN_LAYER_SHARE_PERCENT[] = {45, 35, 20};   // 各層佔雨滴總數的百分比（加起來 100）
constexpr float RAIN_SPEED_JITTER = 0.1f;                     // 每滴速度的隨機偏差（±10%）

// Z / X 鍵（密度，三個場景共用）：每格畫面面積平均有幾滴雨，由稀疏到密集（檔位數 = 陣列長度）
constexpr float RAIN_DENSITY_LEVELS[] = {0.010f, 0.028f, 0.063f};

// 雨滴的橫向速度 = 側風風速 × RAIN_WIND_FOLLOW（1 = 完全跟著風走）；垂直速度不受風影響。
// 雨絲斜率由側風風速與近層落速自動換算（見 docs/DESIGN.md §6）；斜率 0.5 約等於 '\' 字元本身的傾斜角。
constexpr float RAIN_WIND_FOLLOW = 1.0f;
// 雨對陣風的反應倍率（1 = 和雪相同）。雨落得快、斜率變化小，不放大就看不出陣風。
// 平常斜率約 0.3，陣風最強時約 0.95；超過 1 雨絲會散成不相連的字元
constexpr float RAIN_GUST_SCALE = 1.4f;
// 實際斜率小於此值時畫成直線，否則畫成 '/' 或 '\'
constexpr float RAIN_VERTICAL_THRESHOLD = 0.2f;
// 垂直雨絲的字元：遠、中、近（¦ 是 U+00A6，窄寬度、各字型都有，用來表現遠處較淡的細絲）
constexpr uint16_t RAIN_VERTICAL_GLYPH[] = {0x00A6, '|', '|'};

// 雨絲顏色（xterm 256 色編號）：每層一組，頭部較亮、尾巴較暗
constexpr int RAIN_HEAD_COLOR[] = {31, 39, 117};
constexpr int RAIN_TAIL_COLOR[] = {24, 32, 39};
// 密度切換的過渡（策略見 docs/DESIGN.md §8）：數量在 RAIN_DENSITY_TRANSITION_SECONDS 秒內趨近目標（約 95%），
// 單一雨滴的淡入淡出時間是 RAIN_FADE_SECONDS；RAIN_FADE_STEPS 是亮度檔位數（越多越細緻，佔用的色位也越多）。
constexpr float RAIN_DENSITY_TRANSITION_SECONDS = 1.5f;
constexpr float RAIN_FADE_SECONDS = 0.6f;
constexpr int   RAIN_FADE_STEPS = 5;

// 水花（多寡與彈多高在 rain_splash.h）：依位置在格子的上半或下半挑字元，移動比較平滑；比近層雨絲的頭部暗一些
constexpr uint16_t RAIN_SPLASH_HIGH = '\'';
constexpr uint16_t RAIN_SPLASH_LOW  = '.';
constexpr int RAIN_SPLASH_COLOR = 74;

constexpr int RAIN_PANEL_BORDER_COLOR = 39;         // 中央看板：邊框
constexpr int RAIN_PANEL_TEXT_COLOR   = 159;        // 中央看板：文字

class RainScene : public Scene {
public:
    RainScene(Wind& wind, const Density& density) : wind_(wind), density_(density) {
        // 調色盤：每層兩個色位（頭部、尾巴）× 亮度檔位，加上看板的邊框與文字
        colors_[0] = sgr256(RAIN_PANEL_BORDER_COLOR, true);
        colors_[1] = sgr256(RAIN_PANEL_TEXT_COLOR, true);
        pal_[PAL_PANEL_BORDER] = colors_[0].c_str();
        pal_[PAL_PANEL_TEXT]   = colors_[1].c_str();
        splashColor_ = sgr256(RAIN_SPLASH_COLOR, false);
        pal_[PAL_SPLASH] = splashColor_.c_str();
        for (int l = 0; l < LAYERS; ++l) {
            for (int k = 0; k < RAIN_FADE_STEPS; ++k) {     // 亮度由暗到亮；最後一檔是原色
                const float f = static_cast<float>(k + 1) / static_cast<float>(RAIN_FADE_STEPS);
                std::string& head = colors_[2 + (2 * l) * RAIN_FADE_STEPS + k];
                std::string& tail = colors_[2 + (2 * l + 1) * RAIN_FADE_STEPS + k];
                head = sgr256(fadeXterm256(RAIN_HEAD_COLOR[l], f), false);
                tail = sgr256(fadeXterm256(RAIN_TAIL_COLOR[l], f), false);
                pal_[rainColor(l, 0, k)] = head.c_str();
                pal_[rainColor(l, 1, k)] = tail.c_str();
            }
        }
    }

    // pal_ 指向自己的字串成員，所以不可複製或搬移
    RainScene(const RainScene&) = delete;
    RainScene& operator=(const RainScene&) = delete;

    void resize(int w, int h) override {
        width_ = w;
        height_ = h;
        for (int l = 0; l < LAYERS; ++l)
            rescatterLayer(l); // 開場就已經在下雨：粒子散佈在整個畫面（不經過過渡）
        splash_.clear();
        panel_ = Rect{};
    }

    void update(float dt) override {
        if (width_ <= 0 || height_ <= 0) return;
        const float slant = currentSlant();
        const float w = static_cast<float>(width_);
        splash_.update(dt);
        for (int l = 0; l < LAYERS; ++l) {
            // 密度改變時，數量平滑地趨近新的目標（穩定時什麼都不做）
            stepPopulation(layers_[l], targetCount(l), dt, RAIN_DENSITY_TRANSITION_SECONDS, RAIN_FADE_SECONDS,
                           pop_[l], [&](Drop& d) { spawn(d, l, /*anywhere=*/true); });
            const float len = static_cast<float>(RAIN_STREAK_LEN[l]);
            for (Drop& d : layers_[l]) {
                const float dy = RAIN_FALL_SPEED[l] * d.speed * dt;
                d.y += dy;
                d.x += slant * dy;
                d.x = std::fmod(d.x, w);          // 橫向環繞：密度不會因為風而偏向某一側
                if (d.x < 0.0f) d.x += w;
                if (l == LAYERS - 1 && !d.dying && d.fade >= 1.0f) splashIfHit(d, dy, slant);   // 只有最近一層濺得起看得見的水花
                if (d.y - len >= static_cast<float>(height_)) {
                    if (d.dying) d.fade = 0.0f;        // 正在淡出的落出畫面就直接結束，不再重生
                    else spawn(d, l, /*anywhere=*/false); // 整條雨絲都落出畫面：從頂端重新落下
                }
            }
        }
    }

    void draw(Cell* grid, int w, int h, const Rect& reserved) override {
        if (w <= 0 || h <= 0) return;
        panel_ = reserved;
        const float slant = currentSlant();
        const bool vertical = std::fabs(slant) < RAIN_VERTICAL_THRESHOLD;
        // 風往右吹，雨往右下落，雨絲從左上連到右下 → '\'；往左吹則是 '/'
        const uint16_t slantGlyph = static_cast<uint16_t>(slant > 0.0f ? '\\' : '/');

        for (int l = 0; l < LAYERS; ++l) {                 // 由遠到近
            const uint16_t glyph = vertical ? RAIN_VERTICAL_GLYPH[l] : slantGlyph;
            for (const Drop& d : layers_[l]) {
                const int level = fadeLevel(d.fade, RAIN_FADE_STEPS);
                if (level < 0) continue;                   // 還沒淡入（完全透明）
                const int headRow = static_cast<int>(std::floor(d.y - 0.5f));
                for (int k = 0; k < RAIN_STREAK_LEN[l]; ++k) {
                    const int cy = headRow - k;            // 從頭部往上，每列一格
                    if (cy < 0 || cy >= h) continue;
                    // 這一列的橫向位置：沿著雨絲往回推 slant × 與頭部的列距
                    const float xr = d.x - slant * (d.y - (static_cast<float>(cy) + 0.5f));
                    int cx = static_cast<int>(std::floor(xr)) % w;
                    if (cx < 0) cx += w;
                    grid[static_cast<size_t>(cy) * w + cx] =
                        Cell{glyph, rainColor(l, k == 0 ? 0 : 1, level)};
                }
            }
        }
        drawSplash(grid, w, h, /*onPanel=*/false);
    }

    void drawOver(Cell* grid, int w, int h) override { drawSplash(grid, w, h, /*onPanel=*/true); }

    bool onKey(int key) override {
        wind_.handleKey(key);   // ← →：風向（風的狀態與 Snow 共用）
        return false;           // 配色固定，不需要整幀重畫；密度由外殼處理（Z / X），實際數量在 update() 裡漸進地趕上
    }

    SceneAmbience ambience() const override {
        SceneAmbience a;   // 落速固定，speed 維持預設值
        a.density = levelFraction(density_.level, DENSITY_LEVEL_COUNT);
        return a;
    }

    const char* const* palette() const override { return pal_; }

private:
    static constexpr int LAYERS = countOf(RAIN_FALL_SPEED);   // 景深層數 = 參數陣列長度
    static constexpr int DENSITY_LEVEL_COUNT = countOf(RAIN_DENSITY_LEVELS);
    static_assert(countOf(RAIN_STREAK_LEN) == LAYERS, "RAIN_STREAK_LEN needs one entry per layer");
    static_assert(countOf(RAIN_LAYER_SHARE_PERCENT) == LAYERS, "RAIN_LAYER_SHARE_PERCENT needs one entry per layer");
    static_assert(countOf(RAIN_VERTICAL_GLYPH) == LAYERS, "RAIN_VERTICAL_GLYPH needs one entry per layer");
    static_assert(countOf(RAIN_HEAD_COLOR) == LAYERS, "RAIN_HEAD_COLOR needs one entry per layer");
    static_assert(countOf(RAIN_TAIL_COLOR) == LAYERS, "RAIN_TAIL_COLOR needs one entry per layer");
    static_assert(RAIN_FADE_STEPS >= 1, "RAIN_FADE_STEPS must be at least 1");
    static constexpr int PAL_SPLASH = PAL_SCENE_0 + 2 * LAYERS * RAIN_FADE_STEPS;
    static_assert(PAL_SPLASH < PAL_SIZE,
                  "too many layers / fade steps for the palette (raise PAL_SIZE)");
    static_assert(DENSITY_LEVEL_COUNT == DENSITY_LEVELS, "RAIN_DENSITY_LEVELS must have DENSITY_LEVELS entries (shared density)");

    // 調色盤索引：第 layer 層、part（0 = 頭部、1 = 尾巴）、亮度檔位 level
    static uint8_t rainColor(int layer, int part, int level) {
        return static_cast<uint8_t>(PAL_SCENE_0 + (2 * layer + part) * RAIN_FADE_STEPS + level);
    }

    // 目前雨絲的斜率（橫向格 / 縱向列，帶正負號，往右為正）：
    // 側風速度換成「列／秒」，除以最近一層的落速得到視覺上的 tanθ，再乘 CELL_ASPECT 換成格數
    float currentSlant() const {
        const float windRowsPerSec = wind_.speedMps(RAIN_GUST_SCALE) * RAIN_WIND_FOLLOW * ROWS_PER_METER;
        return windRowsPerSec / RAIN_FALL_SPEED[LAYERS - 1] * CELL_ASPECT;
    }

    struct Drop {
        float x = 0.0f, y = 0.0f; // 頭部位置（格子座標；格子 c 涵蓋 [c, c+1)），y 可為負（還在畫面上方）
        float speed = 1.0f;       // 這一滴的速度倍率（接近 1）
        float fade = 1.0f;        // 可見度 0 ~ 1：切換密度時新的雨滴由 0 淡入，要消失的淡出到 0
        bool  dying = false;      // 正在淡出（淡到 0 就移除，不再重生）
    };

    // 這一幀落下 dy 列的雨滴，頭部剛好越過看板上緣或地面時濺起水花。雨照舊從看板後面落下，下方才不會少一塊雨
    void splashIfHit(const Drop& d, float dy, float slant) {
        const auto crossed = [&](int row) {
            const float edge = static_cast<float>(row);
            return d.y >= edge && d.y - dy < edge;
        };
        const auto xAt = [&](int row) {                 // 越過第 row 列上緣時的橫向位置（橫向環繞）
            const float w = static_cast<float>(width_);
            const float x = std::fmod(d.x - slant * (d.y - static_cast<float>(row)), w);
            return x < 0.0f ? x + w : x;
        };
        const float windVx = slant * RAIN_FALL_SPEED[LAYERS - 1];
        const int top = panel_.y0 + 1;                  // 看板的上框線（保留區四周各有 1 格留白）
        if (panel_.x1 > panel_.x0 && top > 0 && crossed(top)) {
            const float x = xAt(top);
            if (x >= static_cast<float>(panel_.x0 + 1) && x < static_cast<float>(panel_.x1 - 1)) splash_.hit(x, top, true, windVx);
        }
        if (crossed(height_)) splash_.hit(xAt(height_), height_, false, windVx);
    }

    void drawSplash(Cell* grid, int w, int h, bool onPanel) const {
        for (const RainSplash::Droplet& d : splash_.droplets()) {
            if (d.onPanel != onPanel) continue;
            const float y = static_cast<float>(d.base) - d.up;
            const int cy = static_cast<int>(std::floor(y));
            const int cx = static_cast<int>(std::floor(d.x));
            if (cy < 0 || cy >= h || cx < 0 || cx >= w) continue;
            grid[static_cast<size_t>(cy) * w + cx] =
                Cell{y - static_cast<float>(cy) < 0.5f ? RAIN_SPLASH_HIGH : RAIN_SPLASH_LOW, static_cast<uint8_t>(PAL_SPLASH)};
        }
    }

    // 重新生成一滴雨。anywhere = true：散佈在整個「一輪行程」上（開場、增加密度時）；
    // false：從畫面頂端上方一點點開始（落出畫面後重生）。兩者在穩態下的垂直分佈一致。
    void spawn(Drop& d, int layer, bool anywhere) const {
        const float len = static_cast<float>(RAIN_STREAK_LEN[layer]);
        d.x = frand() * static_cast<float>(width_);
        d.y = anywhere ? -len + frand() * (static_cast<float>(height_) + 2.0f * len)
                       : -frand() * len;
        d.speed = 1.0f + (frand() * 2.0f - 1.0f) * RAIN_SPEED_JITTER;
    }

    size_t targetCount(int layer) const {
        const double total = static_cast<double>(width_) * height_ * RAIN_DENSITY_LEVELS[density_.level];
        return static_cast<size_t>(std::lround(total * RAIN_LAYER_SHARE_PERCENT[layer] / 100.0));
    }

    // 立刻把這一層重新散佈成目前密度與視窗大小對應的數量（開場、視窗縮放時用，不經過過渡）
    void rescatterLayer(int layer) {
        std::vector<Drop>& v = layers_[layer];
        v.clear();
        pop_[layer] = PopulationState{};
        const size_t n = targetCount(layer);
        while (v.size() < n) {
            Drop d;
            spawn(d, layer, /*anywhere=*/true);
            v.push_back(d);
        }
    }

    Wind& wind_;
    const Density& density_;   // 外殼持有、三個場景共用
    int width_ = 0, height_ = 0;
    std::vector<Drop> layers_[LAYERS];
    PopulationState pop_[LAYERS];
    RainSplash splash_;
    Rect panel_;               // 看板的保留區（最近一次繪製時的；關閉時為空矩形）
    std::string splashColor_;
    std::string colors_[2 + 2 * LAYERS * RAIN_FADE_STEPS];
    const char* pal_[PAL_SIZE] = {};
};

} // namespace

std::unique_ptr<Scene> makeRainScene(Wind& wind, const Density& density) { return std::make_unique<RainScene>(wind, density); }
