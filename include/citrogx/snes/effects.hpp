// ARM scanline effects. Supply decoded data and retain the row arrays for scanBands.
#pragma once
#include "citrogx/snes/layers.hpp"
#include "citrogx/snes/math.hpp"

namespace citrogx::snes {

// Horizontal effects preserve Y. A pair starts one signed 8.8 step from
// the center on each side. The complement includes the extra pixel at zero.
constexpr bool symmetricRows(std::span<ScanRow> rows, std::int16_t gradient, std::int16_t base,
                             bool complement = false) {
    if (rows.empty() || rows.size() > 1024 || rows.size() % 2) {
        return false;
    }
    const unsigned half = unsigned(rows.size() / 2);
    std::int32_t sum = 0;
    for (unsigned i = 0; i < half; ++i) {
        sum += gradient;
        const int delta = sum >> 8;
        rows[half - i - 1].x = wrap16(base + delta);
        rows[half + i].x = wrap16(base + (complement ? ~delta : delta));
    }
    return true;
}

constexpr void constantRows(std::span<ScanRow> rows, std::int16_t position, std::int16_t scroll) {
    const auto offset = wrap16(128 + (position >> 3) + scroll);
    for (auto& row : rows) {
        row.x = offset;
    }
}

constexpr bool rotationRows(std::span<ScanRow> rows, std::int16_t roll, std::int16_t position,
                            std::int16_t scroll) {
    return symmetricRows(rows, wrap16((~int(roll)) >> 7), wrap16((position >> 3) + scroll), true);
}

constexpr std::int16_t tunnelSlope(std::int16_t position) {
    return wrap16(4 * int(position) + (position >> 2));
}

constexpr bool tunnelRows(std::span<ScanRow> rows, std::int16_t position) {
    return symmetricRows(rows, tunnelSlope(position), 128);
}

// Select a run table with the previous camera Z. Each byte carries the row
// count in bits 0..6. Bit 7 selects the far Y offset. Zero holds the last
// offset to the bottom of the screen. Horizontal offsets remain intact.
constexpr unsigned tunnelPhase(std::uint16_t previousZ) {
    return (previousZ >> 3) & 31;
}

constexpr void tunnelOffsets(std::span<ScanRow> rows, std::span<const std::uint8_t> runs,
                             unsigned lead = 10, std::int16_t nearY = 24, std::int16_t farY = 280) {
    std::int16_t offset = 0;
    for (auto& row : rows) {
        if (!lead && !runs.empty()) {
            const unsigned count = runs.front() & 127;
            if (count) {
                offset = (runs.front() & 128) ? farY : nearY;
                runs = runs.subspan(1);
                lead = count;
            } else {
                runs = {};
            }
        }
        row.y = offset;
        if (lead) {
            --lead;
        }
    }
}

// A periodic signed displacement table. Phase is the index on entry and is
// decremented once per frame. The first lower row advances to the next sample.
// Empty shifts gives full amplitude. Otherwise index the shift table by the
// number of lower rows remaining, including this row. Use position 0 for flat water.
constexpr bool waterRows(std::span<ScanRow> rows, std::span<const std::int8_t> wave, unsigned& phase,
                         std::int16_t position = 0, std::span<const std::uint8_t> shifts = {}) {
    if (phase >= wave.size() || wave.size() > 65535 ||
        (!shifts.empty() && shifts.size() <= rows.size() / 2) || !tunnelRows(rows, position)) {
        return false;
    }
    phase = phase ? phase - 1 : unsigned(wave.size() - 1);
    unsigned index = phase, hold = 0;
    const unsigned half = unsigned(rows.size() / 2);
    for (unsigned i = 0; i < half; ++i) {
        if (!hold) {
            if (++index == wave.size()) {
                index = 0;
            }
            hold = 1 + (i >> 3);
        }
        --hold;
        const int delta = asr32(wave[index], shifts.empty() ? 0 : shifts[half - i]);
        rows[half + i].x = wrap16(rows[half + i].x + delta);
    }
    return true;
}

struct TableMotion {
    std::uint16_t phase{}, countdown{320};
    std::int16_t position{}, step{};
};

// Mirror a noise, wave or zigzag table. Advance three samples per frame,
// reversing the gradient motion at the end of each 320-frame interval.
constexpr bool tableRows(std::span<ScanRow> rows, std::span<const std::int8_t> samples,
                         TableMotion& motion, std::int16_t scroll = 0) {
    if (samples.size() > 65535 || motion.phase >= samples.size() || !motion.countdown || rows.empty() ||
        rows.size() > 1024 || rows.size() % 2) {
        return false;
    }
    if (!--motion.countdown) {
        motion.step = wrap16(-int(motion.step));
        motion.countdown = 320;
    }
    motion.position = add16(motion.position, motion.step);
    motion.phase = std::uint16_t((motion.phase + 3u) % samples.size());
    symmetricRows(rows, tunnelSlope(motion.position), wrap16(512 + scroll));
    unsigned pos = motion.phase;
    const unsigned half = unsigned(rows.size() / 2);
    for (unsigned i = 0; i < half; ++i) {
        rows[half - 1 - i].x = rows[half + i].x = wrap16(rows[half + i].x + samples[pos]);
        if (++pos == samples.size()) {
            pos = 0;
        }
    }
    return true;
}

// This returns the visible offsets only. The caller owns any HDMA control bytes.
constexpr bool oscillationRows(std::span<ScanRow> rows, std::span<const std::int8_t> samples,
                               unsigned& phase) {
    if (samples.size() > 65535 || phase >= samples.size() || !symmetricRows(rows, 0, 128)) {
        return false;
    }
    phase = phase ? phase - 1 : unsigned(samples.size() - 1);
    const unsigned half = unsigned(rows.size() / 2);
    unsigned pos = phase;
    for (unsigned i = 0; i < half; ++i) {
        rows[half - 1 - i].x = rows[half + i].x = 128 + samples[pos];
        if (++pos == samples.size()) {
            pos = 0;
        }
    }
    return true;
}

// Inclusive window edges in source pixels. A reversed interval is empty.
struct WindowRow {
    std::uint16_t left{1}, right{};
    constexpr bool operator==(const WindowRow&) const = default;
};
struct WipeEdge {
    std::uint8_t x0, y0, x1, y1;
    bool right;
};

// Update caller-initialized left and right tables in order. An edge writes
// the last X visited on a row. Normalize the two tables after the whole frame.
// Preserve every untouched row. Coincident edges extend one pixel left,
// except at zero where the interval holds just pixel zero.
// The original source starts at X=16. Supply 0 for unpadded coordinates.
constexpr void wipeWindow(std::span<WindowRow> rows, std::span<const WipeEdge> edges,
                          std::uint8_t originX = 16) {
    std::array<bool, 256> touched{}; // Input Y coordinates are bytes.
    for (auto e : edges) {
        const int dx = int(e.x1) - e.x0, dy = int(e.y1) - e.y0;
        const int w = dx < 0 ? -dx : dx, h = dy < 0 ? -dy : dy;
        for (int i = 0; i <= h; ++i) {
            const unsigned row = unsigned(e.y0 + (dy < 0 ? -i : i));
            if (row >= rows.size()) {
                continue;
            }
            // At a tie step toward the second endpoint. For shallow lines
            // invert this rule to find the last sample before the next row.
            const int along = i == h ? w : w <= h ? (i * w + h / 2) / h : ((i + 1) * w - w / 2 - 1) / h;
            touched[row] = true;
            auto& bound = e.right ? rows[row].right : rows[row].left;
            bound = std::uint16_t(originX + e.x0 + (dx < 0 ? -along : along));
        }
    }
    for (unsigned i = 0; i < touched.size() && i < rows.size(); ++i) {
        if (!touched[i]) {
            continue;
        }
        auto& row = rows[i];
        if (row.left == row.right && row.left) {
            --row.left;
        } else if (row.left > row.right) {
            std::swap(row.left, row.right);
        }
    }
}

// A filled midpoint circle in the color window. Select the visible source
// area with inclusive X limits. Colors and layer enables belong to the caller.
constexpr void circleWindow(std::span<WindowRow> rows, std::int16_t cx, std::int16_t cy,
                            std::uint16_t radius, std::uint16_t left = 16, std::uint16_t right = 240) {
    std::fill(rows.begin(), rows.end(), WindowRow{});
    auto put = [&](int y, int extent) {
        if (y < 0 || unsigned(y) >= rows.size()) {
            return;
        }
        const int l = std::max<int>(left, cx - extent), r = std::min<int>(right, cx + extent);
        if (l <= r) {
            rows[y] = {std::uint16_t(l), std::uint16_t(r)};
        }
    };
    int x = 0, y = radius, error = 1 - y;
    while (x <= y) {
        put(cy - y, x);
        put(cy + y, x);
        put(cy - x, y);
        put(cy + x, y);
        ++x;
        if (error >= 0) {
            error -= 2 * --y;
        }
        error += 2 * x + 1;
    }
}

// Coalesce identical intervals and emit half-open logical rectangles.
template <class Emit> constexpr bool windowBands(std::span<const WindowRow> rows, Emit&& emit) {
    if (rows.size() > 1024) {
        return false;
    }
    for (unsigned i = 0; i < rows.size();) {
        const auto row = rows[i];
        unsigned end = i + 1;
        while (end < rows.size() && rows[end] == row) {
            ++end;
        }
        if (row.left <= row.right) {
            if (row.right >= 1024 ||
                !emit(QuadRect{row.left, i, unsigned(row.right - row.left + 1), end - i})) {
                return false;
            }
        }
        i = end;
    }
    return true;
}
} // namespace citrogx::snes
