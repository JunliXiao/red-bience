// Matrix 文字雨場景。參數與類別都在本檔，對外只有工廠函式 makeMatrixScene()（見 docs/DESIGN.md §4、§7）。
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
#include "core/util.h"
#include "core/wind.h"

namespace {

// ---- 可調參數 ----
// 以下所有「檔位」陣列：檔位數 = 陣列長度，增減元素即可（預設檔位必須在範圍內，編譯時會檢查）。
// C 鍵：基礎落下速度（列／秒），由慢到快
constexpr float SPEED_LEVELS[] = {8.0f, 14.0f, 24.0f};
constexpr int   DEFAULT_SPEED_LEVEL = 1;            // 預設用「中」

// Z / X 鍵（密度，三個場景共用）：雨滴離開畫面後，到下一滴出現前最多空幾列，由稀疏到密集
// （數字越大越稀疏；0 表示一離開就立刻從頂端再下一滴）
constexpr int   GAP_LEVELS[] = {120, 30, 0};

// 每一欄的速度會乘上一個隨機倍率，讓雨滴不要整齊劃一
constexpr float SPEED_FACTOR_MIN = 0.6f;
constexpr float SPEED_FACTOR_MAX = 1.4f;

constexpr int   TAIL_MIN = 6;                       // 尾巴長度範圍（列）
constexpr int   TAIL_MAX = 17;
constexpr int   BODY_RATIO_PERCENT = 60;            // 尾巴前段佔幾 % 用較亮的顏色

// 尾巴上的字元平常停留不動，每幀每格有千分之幾的機率換成別的字（越大越閃）
constexpr int   FLICKER_PER_MILLE = 30;

class MatrixScene : public Scene {
public:
    explicit MatrixScene(const Density& density) : density_(density), appliedDensity_(density.level) {
        // 半形片假名 U+FF71–FF9D（共 45 個）與英數字元集。
        // 每個元素在終端機都精準佔 1 格寬度，字元直接以碼點表示，不依賴原始碼檔案的編碼。
        for (uint16_t cp = 0xFF71; cp <= 0xFF9D; ++cp) chars_.push_back(cp);
        for (char c = '0'; c <= '9'; ++c) chars_.push_back(static_cast<uint16_t>(c));
        for (char c = 'A'; c <= 'Z'; ++c) chars_.push_back(static_cast<uint16_t>(c));
        for (const char* p = "@#$%&*"; *p; ++p) chars_.push_back(static_cast<uint16_t>(*p));
        rebuildPalette();
    }
    MatrixScene(const MatrixScene&) = delete;

    void resize(int w, int h) override {
        width_ = w;
        height_ = h;
        drops_.resize(w);
        headRows_.resize(w);
        for (int x = 0; x < w; ++x)
            initDrop(drops_[x], h); // 開場散佈在畫面上方 0 ~ height 列之外
        rainGlyph_.assign(static_cast<size_t>(w) * h, 0);
        appliedDensity_ = density_.level;
    }

    // 更新雨滴座標：依「實際經過的時間」前進，而不是每幀固定走一格
    void update(float dt) override {
        syncDensity();
        const float baseStep = SPEED_LEVELS[speedLevel_] * dt;
        for (auto& d : drops_) {
            d.pos += baseStep * d.speedFactor;
            if (d.pos - d.tailLen > height_) {
                // 整條尾巴都離開畫面了：依目前密度決定下一滴多久之後出現
                initDrop(d, GAP_LEVELS[density_.level]);
            }
        }
    }

    void draw(Cell* grid, int w, int h, const Rect& reserved) override {
        // 每欄頭部的整數列只需每幀算一次，不用在每個格子裡重算
        for (int x = 0; x < w; ++x)
            headRows_[x] = static_cast<int>(std::floor(drops_[x].pos));

        for (int y = 0; y < h; ++y) {
            const bool rowReserved = (y >= reserved.y0 && y < reserved.y1);
            for (int x = 0; x < w; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                uint16_t& glyph = rainGlyph_[idx];

                if (rowReserved && x >= reserved.x0 && x < reserved.x1) {
                    glyph = 0; // 看板底下不畫雨，也不留字元
                    continue;  // grid 已經是空白
                }

                const int headY = headRows_[x];
                const int tailLen = drops_[x].tailLen;

                if (y <= headY && y >= headY - tailLen) {
                    // 雨滴經過這格：第一次被蓋到時才抽字，之後字元留在原地；
                    // 只有尾巴上的格子會偶爾換字（頭部不換），形成零星閃動
                    if (glyph == 0 || (y != headY && std::rand() % 1000 < FLICKER_PER_MILLE))
                        glyph = chars_[std::rand() % chars_.size()];

                    uint8_t color;
                    if (y == headY)
                        color = C_HEAD;
                    else // 整數比較，避開浮點運算
                        color = ((headY - y) * 100 < tailLen * BODY_RATIO_PERCENT) ? C_BODY : C_TAIL;
                    grid[idx] = Cell{glyph, color};
                } else {
                    glyph = 0; // 尾巴離開這格，字元消失
                }
            }
        }
    }

    bool onKey(int key) override {
        switch (key) {
        case ' ': // 空白鍵切換配色
            themeIndex_ = (themeIndex_ + 1) % THEME_COUNT;
            rebuildPalette();
            return true; // 格子內容沒變、只有顏色碼變了，所以要整幀重畫
        case 'C': // 落下速度循環
            speedLevel_ = (speedLevel_ + 1) % SPEED_LEVEL_COUNT;
            return false;
        default:
            return false;
        }
    }

    SceneAmbience ambience() const override {
        return {levelFraction(density_.level, DENSITY_LEVEL_COUNT), levelFraction(speedLevel_, SPEED_LEVEL_COUNT)};
    }

    const char* const* palette() const override { return pal_; }

private:
    // 這個場景自己用的色位
    static constexpr uint8_t C_HEAD = PAL_SCENE_0;
    static constexpr uint8_t C_BODY = PAL_SCENE_0 + 1;
    static constexpr uint8_t C_TAIL = PAL_SCENE_0 + 2;

    // 三種顏色主題（警報紅 / 賽博龐克粉藍 / 駭客綠）；第一種是啟動時的配色
    struct Theme {
        const char* head;
        const char* body;
        const char* tail;
        const char* box;
    };
    static constexpr Theme THEMES[] = {
        {"\x1B[1;93m", "\x1B[38;5;196m", "\x1B[38;5;88m",  "\x1B[1;38;5;196m"},
        {"\x1B[1;97m", "\x1B[38;5;51m",  "\x1B[38;5;201m", "\x1B[1;38;5;213m"},
        {"\x1B[1;97m", "\x1B[38;5;46m",  "\x1B[38;5;22m",  "\x1B[1;38;5;46m"}
    };
    static constexpr const char* COLOR_WHITE = "\x1B[1;97m"; // 看板文字用的白色

    // 檔位數量由資料推導（增減上面參數陣列的元素即可），並在編譯時檢查預設值有效
    static constexpr int THEME_COUNT = countOf(THEMES);
    static constexpr int SPEED_LEVEL_COUNT = countOf(SPEED_LEVELS);
    static constexpr int DENSITY_LEVEL_COUNT = countOf(GAP_LEVELS);
    static_assert(DEFAULT_SPEED_LEVEL >= 0 && DEFAULT_SPEED_LEVEL < SPEED_LEVEL_COUNT,
                  "DEFAULT_SPEED_LEVEL is out of range");
    static_assert(DENSITY_LEVEL_COUNT == DENSITY_LEVELS, "GAP_LEVELS must have DENSITY_LEVELS entries (shared density)");

    // 每一欄一滴雨：位置用浮點數，才能依「經過時間」平滑前進
    struct Drop {
        float pos = 0.0f;         // 頭部所在的列，可為小數；負數表示還在畫面上方排隊
        float speedFactor = 1.0f; // 這一欄的速度倍率
        int   tailLen = TAIL_MIN;
    };

    // 重新生成一滴雨：從畫面上方 0 ~ maxAbove 列之外開始，速度倍率與尾巴長度重新隨機
    static void initDrop(Drop& d, int maxAbove) {
        d.pos = -static_cast<float>(std::rand() % std::max(1, maxAbove));
        float r = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
        d.speedFactor = SPEED_FACTOR_MIN + (SPEED_FACTOR_MAX - SPEED_FACTOR_MIN) * r;
        d.tailLen = TAIL_MIN + std::rand() % (TAIL_MAX - TAIL_MIN + 1);
    }

    // 共用的密度變了：還在畫面上方排隊的雨滴立刻依新密度重抽位置，已在畫面上的讓它自然落完
    void syncDensity() {
        if (density_.level == appliedDensity_) return;
        appliedDensity_ = density_.level;
        for (auto& d : drops_) {
            if (d.pos < 0.0f)
                d.pos = -static_cast<float>(std::rand() % std::max(1, GAP_LEVELS[density_.level]));
        }
    }

    void rebuildPalette() {
        const Theme& t = THEMES[themeIndex_];
        pal_[PAL_PANEL_BORDER] = t.box;
        pal_[PAL_PANEL_TEXT]   = COLOR_WHITE;
        pal_[C_HEAD] = t.head;
        pal_[C_BODY] = t.body;
        pal_[C_TAIL] = t.tail;
    }

    int width_ = 0, height_ = 0;
    std::vector<uint16_t> chars_;      // 雨滴字元集（碼點）
    std::vector<Drop> drops_;
    std::vector<int> headRows_;        // 每欄雨滴頭部所在的整數列（每幀只算一次）
    std::vector<uint16_t> rainGlyph_;  // 每格目前停留的雨滴字元（0 = 沒有），字元會跟著格子留在原地
    int themeIndex_ = 0;               // 空白鍵切換
    int speedLevel_ = DEFAULT_SPEED_LEVEL;     // C 鍵切換
    const Density& density_;                   // 外殼持有、三個場景共用
    int appliedDensity_;                       // 已經套用到排隊中雨滴的檔位（變了就重抽，見 syncDensity）
    const char* pal_[PAL_SIZE] = {};
};

} // namespace

std::unique_ptr<Scene> makeMatrixScene(const Density& density) { return std::make_unique<MatrixScene>(density); }
