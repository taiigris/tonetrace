// Drawing for the Windows editor: Direct2D shapes and DirectWrite text behind a small API that mirrors the Cocoa helpers
// of TTRTheme.h (fill / stroke rounded rects, single-line text centred in a rect, text widths). Coordinates are DIPs
// with y pointing down; colours are sRGB hex like on macOS, so both editors share the exact palette.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct ID2D1Factory;
struct ID2D1RenderTarget;
struct ID2D1SolidColorBrush;
struct ID2D1PathGeometry;
struct IDWriteFactory;

namespace ttr::win {

struct Point {
    double x = 0, y = 0;
};

struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
    double maxX() const { return x + w; }
    double maxY() const { return y + h; }
    double midX() const { return x + w / 2; }
    double midY() const { return y + h / 2; }
    bool contains(Point p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
    bool contains(const Rect& r) const { return r.x >= x && r.y >= y && r.maxX() <= maxX() && r.maxY() <= maxY(); }
    bool intersects(const Rect& r) const { return r.x < maxX() && x < r.maxX() && r.y < maxY() && y < r.maxY(); }
    Rect inset(double dx, double dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
    Rect offset(double dx, double dy) const { return {x + dx, y + dy, w, h}; }
    bool operator==(const Rect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

struct Color {
    float r = 0, g = 0, b = 0, a = 1;
};
inline Color hex(uint32_t rgb, double alpha = 1.0) {
    return {float((rgb >> 16) & 0xFF) / 255.0f, float((rgb >> 8) & 0xFF) / 255.0f, float(rgb & 0xFF) / 255.0f, float(alpha)};
}
// a mixed with `fraction` of b (NSColor blendedColorWithFraction).
inline Color blend(Color a, Color b, double fraction) {
    const float f = float(fraction);
    return {a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f, a.a + (b.a - a.a) * f};
}

enum class Weight { Regular = 400, Medium = 500, Semibold = 600, Bold = 700, Heavy = 800 };
enum class Align { Left, Center, Right };
enum class Trim { Clip, Middle };  // what happens to text wider than its rect

struct Font {
    double size = 13;
    Weight weight = Weight::Regular;
    bool tabular = false;  // monospaced digits (TTRMono)
};
inline Font uiFont(double size, Weight weight = Weight::Regular) { return {size, weight, false}; }
inline Font monoFont(double size, Weight weight = Weight::Medium) { return {size, weight, true}; }

// A vector path in DIPs (lines and cubic curves), filled or stroked by Gfx.
class Path {
public:
    void moveTo(double x, double y);
    void lineTo(double x, double y);
    void curveTo(double x1, double y1, double x2, double y2, double x, double y);
    void close();
    bool empty() const { return ops_.empty(); }

    struct Op {
        enum Kind { Move, Line, Curve, Close } kind;
        double v[6];
    };
    const std::vector<Op>& ops() const { return ops_; }

private:
    std::vector<Op> ops_;
};

// Shared Direct2D / DirectWrite factories (process-wide, created on first use).
ID2D1Factory* d2dFactory();
IDWriteFactory* dwriteFactory();

class Gfx {
public:
    explicit Gfx(ID2D1RenderTarget* target);
    ~Gfx();
    Gfx(const Gfx&) = delete;
    Gfx& operator=(const Gfx&) = delete;

    // ---- shapes ----
    void fillRect(const Rect& r, Color c);
    void fillRounded(const Rect& r, double radius, Color c);
    void strokeRounded(const Rect& r, double radius, Color c, double width = 1.0);  // inside the rect, like TTRStrokeRounded
    void fillEllipse(const Rect& r, Color c);
    void strokeEllipse(const Rect& r, Color c, double width);
    void line(double x0, double y0, double x1, double y1, Color c, double width, bool roundCaps = true);
    void fillPath(const Path& p, Color c, bool evenOdd = false);
    void strokePath(const Path& p, Color c, double width, bool roundCaps = true, const std::vector<float>& dashes = {});

    // ---- text ----
    // Single line, vertically centred in `r`, clipped at its edges (TTRDrawText). `kern` adds space after every glyph.
    void text(const std::string& utf8, const Rect& r, const Font& f, Color c, Align a = Align::Left, double kern = 0.0, Trim trim = Trim::Clip);
    // Word-wrapped text starting at the top of `r` (at most as many lines as fit).
    void textWrapped(const std::string& utf8, const Rect& r, const Font& f, Color c, Align a = Align::Left, bool underline = false);
    double textWidth(const std::string& utf8, const Font& f, double kern = 0.0);
    double wrappedHeight(const std::string& utf8, double width, const Font& f);

    // ---- state ----
    void pushClip(const Rect& r);
    void popClip();
    void pushOpacity(double alpha);  // everything until popOpacity is drawn with this alpha (disabled controls)
    void popOpacity();
    void translate(double dx, double dy);  // relative to the current origin
    Point origin() const { return {ox_, oy_}; }
    void setOrigin(Point p);

    ID2D1RenderTarget* target() const { return rt_; }

private:
    ID2D1SolidColorBrush* brush(Color c);
    void applyTransform();

    ID2D1RenderTarget* rt_;
    ID2D1SolidColorBrush* brush_ = nullptr;
    double ox_ = 0, oy_ = 0;
    int opacityDepth_ = 0;
};

// Measures text without a render target (layout code that runs outside drawing).
double measureText(const std::string& utf8, const Font& f, double kern = 0.0);

}  // namespace ttr::win
