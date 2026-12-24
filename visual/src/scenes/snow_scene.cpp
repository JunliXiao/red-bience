// Snow 雪場景。參數與類別都在本檔，對外只有工廠函式 makeSnowScene()（見 docs/DESIGN.md §4、§7）。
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
#include "scenes/panel_snow.h"
#include "scenes/snow_ground.h"
#include "scenes/snow_spray.h"

namespace {

// ---- 可調參數 ----
// 景深層由遠到近；層數由第一個陣列的長度決定，所有「每層一個值」的陣列長度須一致（見 docs/DESIGN.md §7）。
constexpr float SNOW_FALL_SPEED[] = {2.5f, 4.5f, 7.0f};      // 落下速度（列／秒），固定不可調；最近一層 ÷ ROWS_PER_METER = 自然落速（約 1 公尺／秒）
constexpr float SNOW_SPEED_JITTER = 0.25f;                    // 每片速度的隨機偏差（±25%）
constexpr int   SNOW_LAYER_SHARE_PERCENT[] = {50, 33, 17};   // 各層佔雪花總數的百分比（加起來 100）

// 左右搖擺：每片雪有自己的相位、頻率與幅度（幅度 = 該層上限 × 0.5~1 的隨機倍率）
constexpr float SNOW_SWAY_AMPLITUDE[] = {0.5f, 1.0f, 1.8f};  // 各層搖擺幅度上限（格）
constexpr float SNOW_SWAY_FREQ_MIN = 0.8f;                    // 搖擺角速度範圍（rad/s；2π / 這個值 = 週期秒數）
constexpr float SNOW_SWAY_FREQ_MAX = 2.0f;

// Z / X 鍵（密度，三個場景共用）：每格畫面面積平均有幾片雪，由稀疏到密集（檔位數 = 陣列長度）
constexpr float SNOW_DENSITY_LEVELS[] = {0.012f, 0.03f, 0.07f};

// 雪花的橫向速度 = 側風風速 × SNOW_WIND_FOLLOW（1 = 完全跟著風走）；垂直速度不受風影響。
// 雪的自然落速慢，同一陣風下比雨飄得斜得多；遠層的橫向速度依落速比例縮小（見 docs/DESIGN.md §6）。
constexpr float SNOW_WIND_FOLLOW = 1.0f;

// 雪花字元（Unicode 碼點）：每列一層（由遠到近），每片雪生成時從該列隨機挑一個，之後不變。
// 每列最多 6 個，不足的自動補 0（0 代表這一列結束，所以字元本身不可為 0）。
// 預設只用 ASCII（寬度一定是 1 格）。換更像雪花的字元前，先讀 docs/DESIGN.md §3 的字元寬度規則
// （例如 U+00B7、U+2022、U+00B0 屬 Ambiguous，U+2744 ❄ 可能變成 emoji），並在 conhost 與 Windows Terminal 都實際看過。
// 候選：U+2219 ∙（寬度為中性，Consolas 有）。
constexpr uint16_t SNOW_GLYPHS[][6] = {
    {'.'},        // 遠
    {'+', '*'},   // 中
    {'*', 'o'},   // 近
};

// 雪花顏色（xterm 256 色編號）：遠 → 近由暗灰到亮白
constexpr int SNOW_COLOR[] = {245, 250, 231};
// 密度切換的過渡（策略見 docs/DESIGN.md §8）：數量在 SNOW_DENSITY_TRANSITION_SECONDS 秒內趨近目標（約 95%），
// 單一雪花的淡入淡出時間是 SNOW_FADE_SECONDS；SNOW_FADE_STEPS 是亮度檔位數（越多越細緻，佔用的色位也越多）。
constexpr float SNOW_DENSITY_TRANSITION_SECONDS = 3.0f;
constexpr float SNOW_FADE_SECONDS = 1.2f;
constexpr int   SNOW_FADE_STEPS = 5;

// 積雪的外觀，地面與看板上緣共用（積多快、多高在 snow_ground.h、panel_snow.h）：每一欄最上面一格依「填滿幾成」由少到多挑字元，下面都是 SNOW_GROUND_BODY_GLYPH。
// 不用 U+2581 ~ U+2588（▁▂▃…），它們屬於 Ambiguous，見 docs/DESIGN.md §3
constexpr uint16_t SNOW_GROUND_TOP_GLYPHS[] = {'.', ':', '*'};
constexpr uint16_t SNOW_GROUND_BODY_GLYPH = '#';
constexpr float SNOW_GROUND_MIN_VISIBLE = 0.15f;    // 最上面一格填不到這個比例就不畫
constexpr int SNOW_GROUND_TOP_COLOR  = 251;         // 表面；比近景的雪花暗，才不會搶過正在飄的雪
constexpr int SNOW_GROUND_BODY_COLOR = 245;         // 內部
// 陣風吹起的細雪（多寡與飛多遠在 snow_spray.h），用表面的顏色；依位置在格子的上半或下半挑字元，移動比較平滑
constexpr uint16_t SNOW_SPRAY_GLYPH_HIGH = '\'';
constexpr uint16_t SNOW_SPRAY_GLYPH_LOW  = '.';

constexpr int SNOW_PANEL_BORDER_COLOR = 250;        // 中央看板：邊框
constexpr int SNOW_PANEL_TEXT_COLOR   = 231;        // 中央看板：文字
// ============================================================

// 每一列（層）至少要有一個字元，否則生成雪花時沒有東西可挑
constexpr bool snowGlyphRowsNonEmpty() {
    for (int r = 0; r < countOf(SNOW_GLYPHS); ++r)
        if (SNOW_GLYPHS[r][0] == 0) return false;
    return true;
}
static_assert(snowGlyphRowsNonEmpty(), "every row of SNOW_GLYPHS needs at least one glyph");

class SnowScene : public Scene {
public:
    SnowScene(Wind& wind, const Density& density) : wind_(wind), density_(density) {
        // 調色盤：看板邊框、看板文字，加上每層 × 亮度檔位的色位
        colors_[0] = sgr256(SNOW_PANEL_BORDER_COLOR, true);
        colors_[1] = sgr256(SNOW_PANEL_TEXT_COLOR, true);
        pal_[PAL_PANEL_BORDER] = colors_[0].c_str();
        pal_[PAL_PANEL_TEXT]   = colors_[1].c_str();
        groundColors_[0] = sgr256(SNOW_GROUND_TOP_COLOR, false);
        groundColors_[1] = sgr256(SNOW_GROUND_BODY_COLOR, false);
        pal_[PAL_GROUND_TOP]  = groundColors_[0].c_str();
        pal_[PAL_GROUND_BODY] = groundColors_[1].c_str();
        for (int l = 0; l < LAYERS; ++l) {
            for (int k = 0; k < SNOW_FADE_STEPS; ++k) {     // 亮度由暗到亮；最後一檔是原色
                const float f = static_cast<float>(k + 1) / static_cast<float>(SNOW_FADE_STEPS);
                std::string& c = colors_[2 + l * SNOW_FADE_STEPS + k];
                c = sgr256(fadeXterm256(SNOW_COLOR[l], f), false);
                pal_[flakeColor(l, k)] = c.c_str();
            }
            for (uint16_t g : SNOW_GLYPHS[l]) {      // 該層的字元表：讀到 0 為止
                if (g == 0) break;
                glyphs_[l].push_back(g);
            }
        }
    }

    // pal_ 指向自己的字串成員，所以不可複製或搬移
    SnowScene(const SnowScene&) = delete;
    SnowScene& operator=(const SnowScene&) = delete;

    void resize(int w, int h) override {
        width_ = w;
        height_ = h;
        for (int l = 0; l < LAYERS; ++l)
            rescatterLayer(l); // 開場就已經在下雪：散佈在整個畫面（不經過過渡）
        const float phase = frand();     // 雪丘與起伏的位置
        ground_.resize(w, h, phase);     // 積雪歸零
        spray_.clear();
        panelSnow_.clear(phase);
    }

    void update(float dt) override {
        if (width_ <= 0 || height_ <= 0) return;
        const float w = static_cast<float>(width_);
        // 側風 → 最近一層的橫向速度（格／秒，帶正負號，往右為正）；其他層依落速比例縮小（透視）
        const float nearVx = wind_.speedMps() * SNOW_WIND_FOLLOW * ROWS_PER_METER * CELL_ASPECT;
        for (int l = 0; l < LAYERS; ++l) {
            const float windVx = nearVx * (SNOW_FALL_SPEED[l] / SNOW_FALL_SPEED[LAYERS - 1]);
            // 密度改變時，數量平滑地趨近新的目標（穩定時什麼都不做）
            stepPopulation(layers_[l], targetCount(l), dt, SNOW_DENSITY_TRANSITION_SECONDS, SNOW_FADE_SECONDS,
                           pop_[l], [&](Flake& f) { spawn(f, l, /*anywhere=*/true); });
            for (Flake& f : layers_[l]) {
                const float yBefore = f.y;
                f.y += SNOW_FALL_SPEED[l] * f.speed * dt;
                f.x += windVx * dt;
                f.phase += f.omega * dt;
                if (f.phase > TWO_PI) f.phase -= TWO_PI;   // dt 有上限（MAX_DT），減一次就夠
                f.x = std::fmod(f.x, w);                   // 橫向環繞：密度不會因為風而偏向某一側
                if (f.x < 0.0f) f.x += w;
                const int col = column(f, width_);
                const bool settled = !f.dying && f.fade >= 1.0f;   // 過渡中的雪花不積雪，切換密度時才不會突增
                if (settled && ground_.maxRows() > 0.0f) panelSnow_.pass(col, yBefore, f.y, flakeAmount());
                const float surface = static_cast<float>(height_) - ground_.rows(col);
                if (f.y >= surface) {
                    if (settled) ground_.land(col, flakeAmount());
                    if (f.dying) f.fade = 0.0f;            // 正在淡出的落出畫面就直接結束，不再重生
                    else spawn(f, l, /*anywhere=*/false);  // 落地：從頂端重新落下
                }
            }
        }
        // 風向轉換途中 |cur| 小於 1，陣風的力道也跟著小
        spray_.update(dt, nearVx, wind_.gust * std::fabs(wind_.cur), ground_, panelSnow_, width_, height_);
        panelSnow_.update(dt, ground_, width_, height_);
        ground_.update(dt);
    }

    void draw(Cell* grid, int w, int h, const Rect& reserved) override {
        if (w <= 0 || h <= 0) return;
        panelSnow_.setPanel(reserved);
        for (int l = 0; l < LAYERS; ++l) {                 // 由遠到近，近的蓋過遠的
            for (const Flake& f : layers_[l]) {
                const int level = fadeLevel(f.fade, SNOW_FADE_STEPS);
                if (level < 0) continue;                   // 還沒淡入（完全透明）
                const int cy = static_cast<int>(std::floor(f.y));
                if (cy < 0 || cy >= h) continue;
                grid[static_cast<size_t>(cy) * w + column(f, w)] = Cell{f.glyph, flakeColor(l, level)};
            }
        }
        for (const SnowSpray::Grain& g : spray_.grains()) {
            const float y = static_cast<float>(h) - g.up;
            const int cy = static_cast<int>(std::floor(y));
            if (cy < 0 || cy >= h) continue;
            const uint16_t glyph = y - static_cast<float>(cy) < 0.5f ? SNOW_SPRAY_GLYPH_HIGH : SNOW_SPRAY_GLYPH_LOW;
            grid[static_cast<size_t>(cy) * w + SnowSpray::column(g, w)] = Cell{glyph, static_cast<uint8_t>(PAL_GROUND_TOP)};
        }
        for (const PanelSnow::Piece& p : panelSnow_.pieces())
            drawSnowColumn(grid, w, h, p.x, static_cast<int>(std::floor(p.bottom)), p.shown);
        for (int x = 0; x < w; ++x) drawSnowColumn(grid, w, h, x, h, ground_.shownRows(x));
    }

    void drawOver(Cell* grid, int w, int h) override {
        for (int x = panelSnow_.left(); x < panelSnow_.right(); ++x)
            drawSnowColumn(grid, w, h, x, panelSnow_.base(), panelSnow_.shownRows(x));
    }

    bool onKey(int key) override {
        wind_.handleKey(key);   // ← →：風向（風的狀態與 Rain 共用）
        return false;           // 配色固定，不需要整幀重畫；密度由外殼處理（Z / X），實際數量在 update() 裡漸進地趕上
    }

    SceneAmbience ambience() const override {
        SceneAmbience a;   // 落速固定，speed 維持預設值
        a.density = levelFraction(density_.level, DENSITY_LEVEL_COUNT);
        return a;
    }

    const char* const* palette() const override { return pal_; }

private:
    static constexpr int LAYERS = countOf(SNOW_FALL_SPEED);   // 景深層數 = 參數陣列長度
    static constexpr int DENSITY_LEVEL_COUNT = countOf(SNOW_DENSITY_LEVELS);
    static_assert(countOf(SNOW_LAYER_SHARE_PERCENT) == LAYERS, "SNOW_LAYER_SHARE_PERCENT needs one entry per layer");
    static_assert(countOf(SNOW_SWAY_AMPLITUDE) == LAYERS, "SNOW_SWAY_AMPLITUDE needs one entry per layer");
    static_assert(countOf(SNOW_COLOR) == LAYERS, "SNOW_COLOR needs one entry per layer");
    static_assert(countOf(SNOW_GLYPHS) == LAYERS, "SNOW_GLYPHS needs one row per layer");
    static_assert(GROUND_LEVELS == DENSITY_LEVELS, "GROUND_ROWS_PER_MINUTE must have DENSITY_LEVELS entries (shared density)");
    static_assert(SNOW_FADE_STEPS >= 1, "SNOW_FADE_STEPS must be at least 1");
    static constexpr int PAL_GROUND_TOP  = PAL_SCENE_0 + LAYERS * SNOW_FADE_STEPS;
    static constexpr int PAL_GROUND_BODY = PAL_GROUND_TOP + 1;
    static_assert(PAL_GROUND_BODY < PAL_SIZE,
                  "too many layers / fade steps for the palette (raise PAL_SIZE)");
    static_assert(DENSITY_LEVEL_COUNT == DENSITY_LEVELS, "SNOW_DENSITY_LEVELS must have DENSITY_LEVELS entries (shared density)");
    static constexpr float TWO_PI = 6.28318531f;

    // 調色盤索引：第 layer 層、亮度檔位 level
    static uint8_t flakeColor(int layer, int level) {
        return static_cast<uint8_t>(PAL_SCENE_0 + layer * SNOW_FADE_STEPS + level);
    }

    struct Flake {
        float x = 0.0f, y = 0.0f; // 基準位置（不含搖擺）；y 可為負（還在畫面上方）
        float phase = 0.0f;       // 搖擺相位（rad）
        float omega = 1.0f;       // 搖擺角速度（rad/s）
        float amp = 1.0f;         // 搖擺幅度（格）
        float speed = 1.0f;       // 落速倍率（接近 1）
        float fade = 1.0f;        // 可見度 0 ~ 1：切換密度時新的雪花由 0 淡入，要消失的淡出到 0
        bool  dying = false;      // 正在淡出（淡到 0 就移除，不再重生）
        uint16_t glyph = '*';
    };

    // 雪花目前畫在哪一欄（基準位置加上搖擺，橫向環繞）
    static int column(const Flake& f, int w) {
        const int cx = static_cast<int>(std::floor(f.x + f.amp * std::sin(f.phase))) % w;
        return cx < 0 ? cx + w : cx;
    }

    // 一片雪落地時的份量（列）：每分鐘要積的列數 ÷ 每欄每分鐘平均落下幾片
    float flakeAmount() const {
        float fallRows = 0.0f;   // 各層落速依數量比例加權的平均（列／秒）
        for (int l = 0; l < LAYERS; ++l) fallRows += SNOW_FALL_SPEED[l] * SNOW_LAYER_SHARE_PERCENT[l] / 100.0f;
        const float landingsPerMinute = SNOW_DENSITY_LEVELS[density_.level] * fallRows * 60.0f;
        return GROUND_ROWS_PER_MINUTE[density_.level] / landingsPerMinute;
    }

    // 畫一欄積雪：底部貼著第 base 列的上緣，往上 rows 列高（地面的 base = 畫面高度）
    static void drawSnowColumn(Cell* grid, int w, int h, int x, int base, float rows) {
        constexpr int TOPS = countOf(SNOW_GROUND_TOP_GLYPHS);
        const auto put = [&](int y, uint16_t glyph, int color) {
            if (x >= 0 && x < w && y >= 0 && y < h) grid[static_cast<size_t>(y) * w + x] = Cell{glyph, static_cast<uint8_t>(color)};
        };
        const int full = static_cast<int>(rows);
        const float part = rows - static_cast<float>(full);
        const bool partVisible = part >= SNOW_GROUND_MIN_VISIBLE;
        for (int r = 0; r < full; ++r) {
            const bool top = r == full - 1 && !partVisible;        // 露在最上面的一格用表面的顏色
            put(base - 1 - r, SNOW_GROUND_BODY_GLYPH, top ? PAL_GROUND_TOP : PAL_GROUND_BODY);
        }
        if (!partVisible) return;
        const float level = (part - SNOW_GROUND_MIN_VISIBLE) / (1.0f - SNOW_GROUND_MIN_VISIBLE);
        put(base - 1 - full, SNOW_GROUND_TOP_GLYPHS[std::min(TOPS - 1, static_cast<int>(level * TOPS))], PAL_GROUND_TOP);
    }

    // 重新生成一片雪。anywhere = true：散佈在整個畫面高度（開場、增加密度時）；
    // false：從畫面頂端上方一點點開始（落出畫面後重生）。兩者在穩態下的垂直分佈一致。
    void spawn(Flake& f, int layer, bool anywhere) const {
        f.x = frand() * static_cast<float>(width_);
        f.y = anywhere ? frand() * static_cast<float>(height_) : -frand();
        f.speed = 1.0f + (frand() * 2.0f - 1.0f) * SNOW_SPEED_JITTER;
        f.phase = frand() * TWO_PI;
        f.omega = SNOW_SWAY_FREQ_MIN + (SNOW_SWAY_FREQ_MAX - SNOW_SWAY_FREQ_MIN) * frand();
        f.amp = SNOW_SWAY_AMPLITUDE[layer] * (0.5f + 0.5f * frand());
        const std::vector<uint16_t>& pool = glyphs_[layer];
        f.glyph = pool[static_cast<size_t>(std::rand()) % pool.size()];
    }

    size_t targetCount(int layer) const {
        const double total = static_cast<double>(width_) * height_ * SNOW_DENSITY_LEVELS[density_.level];
        return static_cast<size_t>(std::lround(total * SNOW_LAYER_SHARE_PERCENT[layer] / 100.0));
    }

    // 立刻把這一層重新散佈成目前密度與視窗大小對應的數量（開場、視窗縮放時用，不經過過渡）
    void rescatterLayer(int layer) {
        std::vector<Flake>& v = layers_[layer];
        v.clear();
        pop_[layer] = PopulationState{};
        const size_t n = targetCount(layer);
        while (v.size() < n) {
            Flake f;
            spawn(f, layer, /*anywhere=*/true);
            v.push_back(f);
        }
    }

    Wind& wind_;
    const Density& density_;   // 外殼持有、三個場景共用
    int width_ = 0, height_ = 0;
    std::vector<Flake> layers_[LAYERS];
    PopulationState pop_[LAYERS];
    std::vector<uint16_t> glyphs_[LAYERS];
    SnowGround ground_;
    SnowSpray spray_;
    PanelSnow panelSnow_;
    std::string groundColors_[2];
    std::string colors_[2 + LAYERS * SNOW_FADE_STEPS];
    const char* pal_[PAL_SIZE] = {};
};

} // namespace

std::unique_ptr<Scene> makeSnowScene(Wind& wind, const Density& density) { return std::make_unique<SnowScene>(wind, density); }
