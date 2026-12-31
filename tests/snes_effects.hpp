#pragma once
#include <citrogx/snes/effects.hpp>
#include <array>

inline bool testSnesEffects() {
    using namespace citrogx;
    using namespace citrogx::snes;
    std::array<ScanRow, 6> rows{};
    constantRows(rows, -9, 3);
    if (rows[0].x != 129 || rows.back().x != 129) {
        return false;
    }

    // Negative half-step, carry at the first pair and a zero-gradient rotation.
    if (!symmetricRows(rows, -128, 128) || rows[0].x != 126 || rows[1].x != 127 || rows[2].x != 127 ||
        rows[5].x != 126) {
        return false;
    }
    if (!rotationRows(rows, -1, -1, 3) || rows[2].x != 2 || rows[3].x != 1) {
        return false;
    }
    if (!rotationRows(rows, 0, 8, 0) || rows[2].x != 0 || rows[3].x != 1) {
        return false;
    }
    if (tunnelSlope(-1) != -5 || !tunnelRows(rows, 64) || rows[0].x != 131 || rows[5].x != 131) {
        return false;
    }
    constexpr std::array<std::uint8_t, 4> runs{1, 130, 0, 1};
    tunnelOffsets(rows, runs, 1);
    if (tunnelPhase(255) != 31 || tunnelPhase(256) != 0 || rows[0].y || rows[1].y != 24 ||
        rows[2].y != 280 || rows.back().y != 280 || rows.back().x != 131) {
        return false;
    }

    constexpr std::array<std::int8_t, 4> wave{8, -9, 12, -7};
    std::array<ScanRow, 20> surface{};
    unsigned phase = 0;
    if (!waterRows(surface, wave, phase) || phase != 3 || surface[9].x != 128 || surface[10].x != 136 ||
        surface[11].x != 119 || surface[18].x != 136 || surface[19].x != 136) {
        return false;
    }
    phase = 1;
    constexpr std::array<std::uint8_t, 4> shifts{0, 0, 1, 2};
    if (!waterRows(rows, wave, phase, 0, shifts) || phase != 0 || rows[3].x != 125 ||
        rows[4].x != 134 || rows[5].x != 121 || rows[5].y != 280) {
        return false;
    }
    if (waterRows(surface, wave, phase, 0, shifts) || phase != 0 || waterRows(rows, {}, phase) ||
        symmetricRows(std::span<ScanRow>{rows}.first(5), 0, 0)) {
        return false;
    }
    TableMotion motion{0, 1, 0, 2};
    if (!tableRows(rows, wave, motion, 1) || motion.countdown != 320 || motion.step != -2 ||
        motion.position != -2 || motion.phase != 3 || rows[2].x != 505 || rows[3].x != 505 ||
        rows[1].x != 520 || rows[4].x != 520) {
        return false;
    }
    if (!oscillationRows(rows, wave, phase) || phase != 3 || rows[2].x != 121 || rows[4].x != 136) {
        return false;
    }

    std::array<WindowRow, 4> wipe{};
    wipeWindow(wipe, {});
    if (wipe[0] != WindowRow{} || wipe[3] != WindowRow{}) {
        return false;
    }
    constexpr std::array<WipeEdge, 2> zero{{{0, 1, 0, 1, false}, {0, 1, 0, 1, true}}};
    wipeWindow(wipe, zero, 0);
    if (wipe[1] != WindowRow{0, 0} || wipe[0] != WindowRow{} || wipe[2] != WindowRow{}) {
        return false;
    }
    wipe.fill({0, 21});
    constexpr std::array<WipeEdge, 3> edges{
        {{3, 0, 3, 2, false}, {8, 0, 2, 2, true}, {0, 3, 5, 3, false}}};
    wipeWindow(wipe, edges);
    if (wipe[0] != WindowRow{19, 23} || wipe[1] != WindowRow{19, 20} || wipe[2] != WindowRow{18, 19} ||
        wipe[3] != WindowRow{20, 21}) {
        return false;
    }

    std::array<WindowRow, 7> disk{};
    circleWindow(disk, 17, 3, 3);
    if (disk[0] != WindowRow{16, 18} || disk[1] != WindowRow{16, 19} || disk[3] != WindowRow{16, 20} ||
        disk[0] != disk[6] || disk[2] != disk[4]) {
        return false;
    }
    unsigned bands = 0, area = 0;
    if (!windowBands(disk,
                     [&](QuadRect box) {
                         ++bands;
                         area += box.width * box.height;
                         return box.x == 16;
                     }) ||
        bands != 5 || area != 29) {
        return false;
    }
    circleWindow(disk, 100, 3, 0);
    if (disk[3] != WindowRow{100, 100} || disk[2].left <= disk[2].right ||
        windowBands(disk, [](QuadRect) { return false; })) {
        return false;
    }
    circleWindow(disk, -50, 3, 8);
    return windowBands(disk, [](QuadRect) { return false; });
}
