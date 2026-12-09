// A minimal retained view tree for the Windows editor, shaped after NSView: every view has a frame in its parent's
// coordinates (y down), draws itself and its children, and gets mouse, wheel and key events. One Host owns the tree and
// either a window (HWND + Direct2D) or an offscreen bitmap (tests, screenshots).
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ui/win/Gfx.h"

typedef struct HWND__* HWND;

namespace ttr::win {

class Host;

enum Modifier : unsigned { kShift = 1, kControl = 2, kAlt = 4 };

struct MouseEvent {
    Point at;            // in the receiving view's coordinates
    unsigned modifiers = 0;
    int clicks = 1;      // 2 for a double click
    bool right = false;  // right button
};

struct WheelEvent {
    Point at;
    unsigned modifiers = 0;
    double dx = 0, dy = 0;  // in "lines" * 10 (like the Cocoa code's non-precise deltas): +dy = away from the user
    bool precise = false;   // a touchpad: dx/dy are pixels
};

enum class Key { Other, Space, Return, Escape, Home, Left, Right, Up, Down };

struct KeyEvent {
    Key key = Key::Other;
    char32_t character = 0;  // lower case letter for shortcuts (Ctrl+O -> 'o')
    unsigned modifiers = 0;
};

class View {
public:
    View() = default;
    virtual ~View() = default;
    View(const View&) = delete;
    View& operator=(const View&) = delete;

    // ---- tree ----
    template <class T, class... Args>
    T* add(Args&&... args) {
        auto child = std::make_unique<T>(std::forward<Args>(args)...);
        T* raw = child.get();
        addChild(std::move(child));
        return raw;
    }
    void addChild(std::unique_ptr<View> child);
    void removeChild(View* child);
    const std::vector<std::unique_ptr<View>>& children() const { return children_; }
    View* parent() const { return parent_; }
    Host* host() const;

    // ---- geometry ----
    const Rect& frame() const { return frame_; }
    void setFrame(const Rect& r);
    Rect bounds() const { return {0, 0, frame_.w, frame_.h}; }
    Point toWindow(Point p) const;   // view -> root coordinates
    Point fromWindow(Point p) const;  // root -> view coordinates
    bool hidden() const { return hidden_; }
    virtual void setHidden(bool hidden);
    bool clipsChildren = false;
    double opacity = 1.0;  // the view and its children (fades)

    // ---- drawing ----
    void setNeedsDisplay();
    virtual void draw(Gfx& g) {}
    void drawTree(Gfx& g);

    // ---- events (return true when handled) ----
    virtual void mouseDown(const MouseEvent& e) {}
    virtual void mouseDragged(const MouseEvent& e) {}
    virtual void mouseUp(const MouseEvent& e) {}
    virtual void mouseMoved(const MouseEvent& e) {}
    virtual void mouseEntered() {}
    virtual void mouseExited() {}
    virtual bool wheel(const WheelEvent& e) { return false; }  // false: the parent gets it
    virtual bool keyDown(const KeyEvent& e) { return false; }
    virtual bool acceptsMouse() const { return true; }  // false: clicks go through to what is behind
    virtual bool wantsMouseMoved() const { return false; }
    // Called after the frame changed.
    virtual void layout() {}

    std::string toolTip;
    bool handCursor = false;

    // Deepest visible view under `p` (root coordinates of this view), or null.
    View* hitTest(Point p);

private:
    std::vector<std::unique_ptr<View>> children_;
    View* parent_ = nullptr;
    Host* host_ = nullptr;  // set on the root only
    Rect frame_;
    bool hidden_ = false;
    friend class Host;
};

// Services the editor needs from the window system (implemented by the HWND host; the offscreen host ignores them).
class Host {
public:
    explicit Host(std::unique_ptr<View> root);
    ~Host();

    View* root() const { return root_.get(); }
    void resize(double width, double height);
    double width() const { return root_->frame().w; }
    double height() const { return root_->frame().h; }

    // ---- window (optional) ----
    // Creates the child window inside `parent`, sized `pixelW` x `pixelH` physical pixels.
    bool attachToWindow(HWND parent, int pixelW, int pixelH);
    void detachFromWindow();
    HWND hwnd() const { return hwnd_; }
    double scale() const { return scale_; }  // physical pixels per DIP
    void setPixelSize(int w, int h);

    // ---- drawing ----
    void setNeedsDisplay();
    void paint();  // draws into the window now (WM_PAINT)
    // Renders the tree offscreen and writes a PNG (`scale` 2 = Retina-like screenshots). False on failure.
    bool writePng(const std::string& path, double scale = 1.0);
    unsigned long drawCount() const { return drawCount_; }
    double lastFrameMs() const { return lastFrameMs_; }

    // ---- input (also the entry points for tests) ----
    void sendMouseDown(Point p, unsigned modifiers = 0, int clicks = 1, bool right = false);
    void sendMouseDragged(Point p, unsigned modifiers = 0);
    void sendMouseUp(Point p, unsigned modifiers = 0);
    void sendMouseMoved(Point p, unsigned modifiers = 0);
    void sendMouseLeft();
    void sendWheel(Point p, double dx, double dy, unsigned modifiers, bool precise);
    bool sendKey(const KeyEvent& e);
    void click(View* v, Point inView);  // down + up at a point of a view
    void clickCentre(View* v);

    // The view that gets keys first (an open overlay); null: the root.
    void setKeyView(View* v) { keyView_ = v; }
    View* keyView() const { return keyView_; }
    // Forget a view that is going away (hover, capture, key focus).
    void forget(View* v);

    // ---- timer ----
    void setTimer(double hz, std::function<void()> tick);  // 0 Hz stops it
    // Called from the timer and by paint: tooltips appear after the pointer rests.
    void updateToolTip();

    // ---- platform services (no-ops without a window) ----
    void showMenu(const std::vector<std::string>& items, const std::vector<int>& checked, const std::vector<bool>& enabled, View* anchor,
                  std::function<void(int)> chosen);  // "-" is a separator
    std::string openFileDialog(const std::string& title, const std::vector<std::string>& extensions);
    std::string saveFileDialog(const std::string& title, const std::string& defaultName, const std::string& extension);
    bool copyText(const std::string& text);
    bool openFolder(const std::string& path);
    // Starts an OLE file drag of `path` (Drag MIDI out). Blocks until the drop ends, like DoDragDrop.
    bool dragFile(const std::string& path);
    // Files dropped on the window (WM_DROPFILES / IDropTarget); `over` is called while a drag hovers (true: accept).
    std::function<bool(const std::string& path)> onDropFile;
    std::function<bool(const std::string& path)> acceptsDropFile;  // null: every file
    std::function<void(bool isOver, bool isAcceptable)> onDragHover;
    // The host window asks to change our size (the editor's resize grip): new size in DIPs.
    std::function<void(double w, double h)> onUserResize;

    // Win32 plumbing (window procedure).
    long long handleMessage(unsigned msg, unsigned long long wParam, long long lParam);

private:
    void createTarget();
    void releaseTarget();
    void dispatchHover(Point p, unsigned modifiers);
    void drawOverlay(Gfx& g);

    std::unique_ptr<View> root_;
    HWND hwnd_ = nullptr;
    struct Impl;
    std::unique_ptr<Impl> impl_;
    double scale_ = 1.0;
    View* capture_ = nullptr;
    View* hover_ = nullptr;
    View* keyView_ = nullptr;
    Point lastPointer_{-1, -1};
    double pointerRestSince_ = 0.0;
    std::string toolTipText_;
    Point toolTipAt_;
    bool toolTipShown_ = false;
    std::function<void()> tick_;
    double timerHz_ = 0.0;
    unsigned long drawCount_ = 0;
    double lastFrameMs_ = 0.0;
    bool inDrag_ = false;
};

double nowSeconds();  // monotonic clock for animations and timers

}  // namespace ttr::win
