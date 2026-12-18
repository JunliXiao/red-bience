#include "core/info_panel.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace {

// 10 格進度條。空格子用 '.'，避免被上色邏輯誤判成邊框字元 '-'
std::string makeBar(int pct) {
    pct = std::max(0, std::min(100, pct));
    int filled = pct / 10;
    return std::string(filled, '#') + std::string(10 - filled, '.');
}

} // namespace

Rect InfoPanel::refresh(int w, int h, const SysInfo& info) {
    if (!visible_) {
        reserved_ = Rect{};
        return reserved_;
    }

    buildLines(info);
    boxH_ = static_cast<int>(lines_.size());
    boxW_ = static_cast<int>(lines_[0].size());
    startY_ = (h - boxH_) / 2;
    startX_ = (w - boxW_) / 2;
    reserved_ = Rect{startX_ - 1, startY_ - 1, startX_ + boxW_ + 1, startY_ + boxH_ + 1};
    return reserved_;
}

void InfoPanel::draw(Cell* grid, int w, int h) const {
    if (!visible_) return;

    const int yBeg = std::max(0, reserved_.y0), yEnd = std::min(h, reserved_.y1);
    const int xBeg = std::max(0, reserved_.x0), xEnd = std::min(w, reserved_.x1);
    for (int y = yBeg; y < yEnd; ++y)
        for (int x = xBeg; x < xEnd; ++x)
            grid[static_cast<std::size_t>(y) * w + x] = Cell{};

    for (int r = 0; r < boxH_; ++r) {
        const int y = startY_ + r;
        if (y < 0 || y >= h) continue;
        for (int c = 0; c < boxW_; ++c) {
            const int x = startX_ + c;
            if (x < 0 || x >= w) continue;
            const char ch = lines_[r][c];
            if (ch == ' ') continue; // 保留區已經清成空白
            const bool isBorder = (ch == '+' || ch == '-' || ch == '|');
            grid[static_cast<std::size_t>(y) * w + x] =
                Cell{static_cast<std::uint16_t>(static_cast<unsigned char>(ch)),
                     isBorder ? PAL_PANEL_BORDER : PAL_PANEL_TEXT};
        }
    }
}

void InfoPanel::buildLines(const SysInfo& info) {
    char dateTimeBuf[32];
    std::snprintf(dateTimeBuf, sizeof(dateTimeBuf), "|  %04d-%02d-%02d  %02d:%02d:%02d  |",
                  info.year, info.month, info.day, info.hour, info.minute, info.second);

    char cpuBuf[32], ramBuf[32];
    std::snprintf(cpuBuf, sizeof(cpuBuf), "|  CPU [%s] %3d%% |", makeBar(info.cpuPercent).c_str(), info.cpuPercent);
    std::snprintf(ramBuf, sizeof(ramBuf), "|  RAM [%s] %3d%% |", makeBar(info.ramPercent).c_str(), info.ramPercent);

    lines_.assign({
        "+------------------------+",
        "|   [ SYSTEM  ONLINE ]   |",
        dateTimeBuf,
        "|------------------------|",
        cpuBuf,
        ramBuf,
        "+------------------------+"
    });

    // 寬度是「每行的字元數」，不是行數。取最長那一行，並把較短的行補空白，
    // 避免之後 lines_[r][c] 越界。
    std::size_t maxW = 0;
    for (const auto& line : lines_)
        maxW = std::max(maxW, line.size());
    for (auto& line : lines_)
        if (line.size() < maxW) line.append(maxW - line.size(), ' ');
}
