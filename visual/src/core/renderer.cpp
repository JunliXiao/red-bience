#include "core/renderer.h"

#include <algorithm>
#include <cstddef>

#include "core/util.h"

void Renderer::resize(int w, int h) {
    w_ = w;
    h_ = h;
    const std::size_t cellCount = static_cast<std::size_t>(w) * h;
    cur_.assign(cellCount, Cell{});
    prev_.assign(cellCount, INVALID_CELL);
    // 預先配置足夠的記憶體空間（以整幀重畫的最壞情況估算），執行期間幾乎零記憶體重新分配
    frame_.reserve(cellCount * 16);
}

void Renderer::invalidate() { std::fill(prev_.begin(), prev_.end(), INVALID_CELL); }

Cell* Renderer::beginFrame() {
    std::fill(cur_.begin(), cur_.end(), Cell{});
    return cur_.data();
}

const std::string& Renderer::present(const char* const* palette) {
    // 開始同步更新（支援的終端機會等整幀收齊才一次顯示，減少撕裂；不支援的會直接忽略）
    frame_ = "\x1B[?2026h";

    const char* curColor = nullptr; // 目前終端機正在使用的顏色（nullptr = 預設）
    int lastY = -1, lastX = -2;     // 上一個輸出的格子位置，用來判斷游標是否已經在正確位置
    bool anyChange = false;

    for (int y = 0; y < h_; ++y) {
        for (int x = 0; x < w_; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * w_ + x;
            const Cell& cell = cur_[idx];
            if (cell == prev_[idx]) continue;

            anyChange = true;
            // 緊接在上一個輸出的格子後面時，游標自己會往右一格，不必再定位
            if (!(y == lastY && x == lastX + 1))
                appendCursorPos(frame_, y + 1, x + 1);

            if (cell.glyph == 0) {
                frame_ += ' '; // 空白看不出前景色，不需要設色
            } else {
                const char* color = palette[cell.color];
                if (color && color != curColor) {
                    curColor = color;
                    frame_ += curColor;
                }
                appendUtf8(frame_, cell.glyph);
            }
            lastY = y;
            lastX = x;
        }
    }

    if (curColor) frame_ += "\x1B[0m"; // 整幀結束才重置一次
    frame_ += "\x1B[?2026l";           // 結束同步更新

    // 這一幀就是螢幕上現在的樣子，下一幀拿它來比對（交換比複製快）
    prev_.swap(cur_);

    if (!anyChange) frame_.clear();
    return frame_;
}
