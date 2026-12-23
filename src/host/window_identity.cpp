#include "host/window_identity.hpp"

#include <memory>

// Xlib のマクロが JUCE の名前と衝突するため、このファイルに閉じ込める
#include <X11/Xlib.h>
#include <X11/Xutil.h>

namespace pipopipo {

void setWindowIdentity(unsigned long window, const std::string& title) {
    const std::unique_ptr<Display, decltype(&XCloseDisplay)> display(XOpenDisplay(nullptr), XCloseDisplay);
    if (display == nullptr)
        return;
    XChangeProperty(display.get(), window, XInternAtom(display.get(), "_NET_WM_NAME", False),
                    XInternAtom(display.get(), "UTF8_STRING", False), 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(title.data()), static_cast<int>(title.size()));
    std::string name = "pipopipo";
    XClassHint hint{name.data(), name.data()};
    XSetClassHint(display.get(), window, &hint);
}

} // namespace pipopipo
