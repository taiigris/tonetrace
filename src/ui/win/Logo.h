// Tonetrace brand drawing for the Windows editor (vector, from the geometry of assets/logo/*.svg, like TTRLogo.mm).
#pragma once
#include "ui/win/View.h"

namespace ttr::win {

void drawMark(Gfx& g, const Rect& r);                  // 512 x 512 units fitted into r
void drawWordmark(Gfx& g, const Rect& r);              // mark + TONETRACE, left aligned, aspect kept
void drawLettering(Gfx& g, const Rect& r, Color c);    // TONETRACE only, centred

constexpr double kWordmarkAspect = 1590.0 / 180.0;
constexpr double kLetteringAspect = 1330.0 / 140.0;

// The clickable wordmark in the top bar (opens About).
class LogoView : public View {
public:
    LogoView() { handCursor = true; }
    std::function<void()> onClick;
    void draw(Gfx& g) override { drawWordmark(g, bounds()); }
    void mouseUp(const MouseEvent& e) override {
        if (bounds().contains(e.at) && onClick) onClick();
    }
};

}  // namespace ttr::win
