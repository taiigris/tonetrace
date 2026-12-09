#include "ui/win/Logo.h"

#include <algorithm>
#include <cstdlib>

namespace ttr::win {

namespace {

constexpr double kMarkSize = 512, kWordW = 1590, kWordH = 180, kWordX = 20, kWordY = 40;
constexpr double kLetterX = 260, kLetterY = 60, kLetterW = 1330, kLetterH = 140;

struct Bar {
    double x, y, w, h;
};
const Bar kTealBars[] = {{64, 216, 40, 80}, {120, 164, 40, 184}, {176, 112, 40, 288}, {204, 136, 244, 32}, {204, 240, 140, 32}, {204, 344, 244, 32}};
const Bar kAccentBar = {368, 240, 80, 32};

// Letters of tonetrace-wordmark.svg (the same path data as TTRLogo.mm).
const char* const kLetterPaths[] = {
    "M260 60h110v24h-43v116h-24V84h-43Z",
    "M415 60h110v140H415Zm24 24v92h62V84Z",
    "M570 200V60h24l62 96V60h24v140h-24l-62-96v96Z",
    "M725 60h100v24h-76v34h66v24h-66v34h76v24H725Z",
    "M870 60h110v24h-43v116h-24V84h-43Z",
    "M1025 200V60h67c29 0 43 15 43 43v16c0 20-8 33-25 39l31 42h-30l-28-39h-34v39Zm24-116v53h40c15 0 22-7 22-21v-11c0-14-7-21-22-21Z",
    "M1180 200l50-140h20l50 140h-26l-11-32h-46l-11 32Zm45-56h30l-15-45Z",
    "M1445 60v24h-60c-17 0-26 9-26 26v40c0 17 9 26 26 26h60v24h-65c-30 0-45-15-45-45v-50c0-30 15-45 45-45Z",
    "M1490 60h100v24h-76v34h66v24h-66v34h76v24h-100Z",
};

bool isNumberStart(char c) { return (c >= '0' && c <= '9') || c == '-' || c == '.'; }

// Minimal SVG path parser (M m L l H h V v C c Z z), mapped through scale s and offset (ox, oy).
void appendSvg(Path& path, const char* d, double s, double ox, double oy) {
    double cx = 0, cy = 0, sx = 0, sy = 0;
    char cmd = 0;
    const char* p = d;
    auto num = [&]() {
        while (*p == ' ' || *p == ',') ++p;
        char* end = nullptr;
        const double v = std::strtod(p, &end);
        p = end;
        return v;
    };
    auto X = [&](double x) { return ox + x * s; };
    auto Y = [&](double y) { return oy + y * s; };
    while (*p) {
        while (*p == ' ' || *p == ',') ++p;
        if (!*p) break;
        if (!isNumberStart(*p)) cmd = *p++;
        const bool rel = cmd >= 'a';
        const double bx = rel ? cx : 0, by = rel ? cy : 0;
        switch (cmd) {
            case 'M': case 'm':
                cx = bx + num(); cy = by + num(); sx = cx; sy = cy;
                path.moveTo(X(cx), Y(cy));
                cmd = rel ? 'l' : 'L';
                break;
            case 'L': case 'l': cx = bx + num(); cy = by + num(); path.lineTo(X(cx), Y(cy)); break;
            case 'H': case 'h': cx = bx + num(); path.lineTo(X(cx), Y(cy)); break;
            case 'V': case 'v': cy = by + num(); path.lineTo(X(cx), Y(cy)); break;
            case 'C': case 'c': {
                const double x1 = bx + num(), y1 = by + num(), x2 = bx + num(), y2 = by + num(), x = bx + num(), y = by + num();
                path.curveTo(X(x1), Y(y1), X(x2), Y(y2), X(x), Y(y));
                cx = x; cy = y;
                break;
            }
            case 'Z': case 'z': path.close(); cx = sx; cy = sy; break;
            default: return;
        }
    }
}

// The mark in units, drawn at offset (ox, oy) with scale s.
void markUnits(Gfx& g, double ox, double oy, double s) {
    auto bar = [&](const Bar& b, Color c) {
        const Rect r{ox + b.x * s, oy + b.y * s, b.w * s, b.h * s};
        g.fillRounded(r, std::min(r.w, r.h) / 2, c);  // every bar of the mark is a full pill
    };
    for (const Bar& b : kTealBars) bar(b, hex(0x2EE6C5));
    bar(kAccentBar, hex(0xFF9F43));
}

void letters(Gfx& g, double ox, double oy, double s, Color c) {
    Path path;
    for (const char* d : kLetterPaths) appendSvg(path, d, s, ox, oy);
    g.fillPath(path, c, true);
}

}  // namespace

void drawMark(Gfx& g, const Rect& r) { markUnits(g, r.x, r.y, std::min(r.w, r.h) / kMarkSize); }

void drawWordmark(Gfx& g, const Rect& r) {
    const double s = std::min(r.w / kWordW, r.h / kWordH);
    const double ox = r.x - kWordX * s, oy = r.y + (r.h - kWordH * s) / 2 - kWordY * s;
    markUnits(g, ox, oy + 14 * s, s * 0.45);
    letters(g, ox, oy, s, hex(0xE6E9EF));
}

void drawLettering(Gfx& g, const Rect& r, Color c) {
    const double s = std::min(r.w / kLetterW, r.h / kLetterH);
    const double ox = r.x + (r.w - kLetterW * s) / 2 - kLetterX * s, oy = r.y + (r.h - kLetterH * s) / 2 - kLetterY * s;
    letters(g, ox, oy, s, c);
}

}  // namespace ttr::win
