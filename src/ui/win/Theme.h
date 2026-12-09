// Colours and small helpers of the Windows editor: the same palette, radii and instrument colours as TTRTheme.h.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "core/Instruments.h"
#include "ui/win/Gfx.h"

namespace ttr::win {

// One neutral grey palette and a single accent (turquoise); red only while recording, white marks a selection.
inline Color kBg() { return hex(0x111214); }
inline Color kPanel() { return hex(0x1A1C1F); }
inline Color kPanelRaised() { return hex(0x212428); }
inline Color kHover() { return hex(0x2A2D31); }
inline Color kBorder() { return hex(0x2A2D31); }
inline Color kAccent() { return hex(0x2EE6C5); }
inline Color kAccentTint() { return hex(0x2EE6C5, 0.16); }
inline Color kOnAccent() { return hex(0x0A1411); }
inline Color kRecord() { return hex(0xFF4D5E); }
inline Color kText() { return hex(0xE7E9EC); }
inline Color kDim() { return hex(0x8B9099); }

constexpr double kRadius = 6.0;  // every flat control

inline std::string noteName(int pitch) {  // scientific pitch notation: MIDI 60 = C4
    static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(names[((pitch % 12) + 12) % 12]) + std::to_string(pitch / 12 - 1);
}

inline bool isBlackKey(int pitch) {
    const int pc = ((pitch % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

// Note colour per instrument: a hue per family, the members of a family step through lightness.
inline uint32_t instrumentRGB(int program) {
    static const uint32_t kFamily[] = {0x2EE6C5, 0x5B8CFF, 0xB7BDD6, 0x3F6FD8, 0x52D68A, 0xA45BFF, 0xFF5C7A,
                                       0xFF8FB1, 0xFFB547, 0xFF7A4D, 0xC6E05A, 0x7FDDFF, 0x9AA4B5};
    const uint32_t base = kFamily[static_cast<int>(ttr::instrumentFamily(program))];
    if (program < 0 || program == ttr::kDrumProgram) return base;
    const double shade = 0.78 + 0.11 * double(program % 4);
    auto channel = [&](int shift) { return uint32_t(std::min(255.0, double((base >> shift) & 0xFF) * shade)) << shift; };
    return channel(16) | channel(8) | channel(0);
}

// "%.1f" dB text of a fader position ("-inf" at the bottom).
inline std::string dbText(float db) {
    if (!std::isfinite(db)) return "-inf";
    char text[16];
    std::snprintf(text, sizeof text, "%.1f", db);
    return text;
}

// The three-letter instrument chip used by the strips and the picker.
inline void drawChip(Gfx& g, const Rect& r, const std::string& text, uint32_t rgb, bool dim) {
    g.fillRounded(r, 5, hex(rgb, dim ? 0.06 : 0.14));
    g.strokeRounded(r, 5, hex(rgb, dim ? 0.25 : 0.55), 1.0);
    g.text(text, r, monoFont(11, Weight::Bold), hex(rgb, dim ? 0.45 : 1.0), Align::Center);
}

}  // namespace ttr::win
