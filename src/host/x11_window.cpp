#include "host/x11_window.hpp"

// Xlib のマクロが JUCE の名前と衝突するため、このファイルに閉じ込める
#include <X11/Xlib.h>
#include <X11/Xutil.h>

namespace pipopipo {

struct X11Window::Connection {
    Connection() : display(XOpenDisplay(nullptr)) {}
    ~Connection() {
        if (display != nullptr)
            XCloseDisplay(display);
    }
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    Display* display;
};

X11Window::X11Window(unsigned long windowToUse)
    : connection(std::make_unique<Connection>()), window(windowToUse) {}

X11Window::~X11Window() = default;

void X11Window::setIdentity(const std::string& title) {
    auto* display = connection->display;
    if (display == nullptr)
        return;
    XChangeProperty(display, window, XInternAtom(display, "_NET_WM_NAME", False),
                    XInternAtom(display, "UTF8_STRING", False), 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(title.data()), static_cast<int>(title.size()));
    std::string name = "pipopipo";
    XClassHint hint{name.data(), name.data()};
    XSetClassHint(display, window, &hint);
    XFlush(display);
}

std::optional<X11Window::Position> X11Window::position() const {
    auto* display = connection->display;
    Position result;
    ::Window child = None;
    if (display == nullptr || !XTranslateCoordinates(display, window, DefaultRootWindow(display), 0, 0,
                                                     &result.x, &result.y, &child))
        return std::nullopt;
    return result;
}

void X11Window::announcePosition() {
    auto* display = connection->display;
    const auto current = position();
    XWindowAttributes attributes{};
    if (!current || !XGetWindowAttributes(display, window, &attributes))
        return;
    XEvent event{};
    event.xconfigure.type = ConfigureNotify;
    event.xconfigure.event = window;
    event.xconfigure.window = window;
    event.xconfigure.x = current->x;
    event.xconfigure.y = current->y;
    event.xconfigure.width = attributes.width;
    event.xconfigure.height = attributes.height;
    XSendEvent(display, window, False, StructureNotifyMask, &event);
    XFlush(display);
}

} // namespace pipopipo
