// IPlugView that embeds the editor into the host window: the Cocoa TTRMainView into an NSView (macOS,
// TonetraceViewMac.mm) or the Direct2D MainView into an HWND (Windows, TonetraceViewWin.cpp).
#pragma once
#include <functional>
#include <memory>

#include "public.sdk/source/common/pluginview.h"
#include "ui/TTRHostBridge.h"

namespace ttr {

class TonetraceView : public Steinberg::CPluginView {
public:
    TonetraceView();
    ~TonetraceView() SMTG_OVERRIDE;

    void setBridge(std::shared_ptr<TTRHostBridge> bridge) { bridge_ = std::move(bridge); }
    void setInitialSize(int width, int height);  // from the stored editor state (before the host attaches the view)
    void resizeFromPlugin(int width, int height);  // asks the host via IPlugFrame::resizeView

    Steinberg::tresult PLUGIN_API isPlatformTypeSupported(Steinberg::FIDString type) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API attached(void* parent, Steinberg::FIDString type) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API removed() SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API onSize(Steinberg::ViewRect* newSize) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API canResize() SMTG_OVERRIDE { return Steinberg::kResultTrue; }
    Steinberg::tresult PLUGIN_API checkSizeConstraint(Steinberg::ViewRect* rect) SMTG_OVERRIDE;

private:
    std::shared_ptr<TTRHostBridge> bridge_;
#ifndef _WIN32
    void* nsView_ = nullptr;  // retained TTRMainView (Objective-C type kept out of this header)
#endif
    bool isResizing_ = false;
#ifdef _WIN32
    double scale() const;      // physical pixels per DIP of the editor window (1 before it is attached)
    void* winHost_ = nullptr;  // ttr::win::Host owning the MainView (Windows types kept out of this header)
    double attachedScale_ = 0.0;
#endif
};

}  // namespace ttr
