#pragma once

#include <memory>
#include <optional>
#include <string>

namespace pipopipo {

// JUCE が扱わない X11 のウィンドウの設定を補う
class X11Window {
public:
    explicit X11Window(unsigned long windowToUse);
    ~X11Window();

    // _NET_WM_NAME と WM_CLASS を設定する。
    // ないと、niri などでタイトルとアプリ ID が空になる。表示する前に呼ぶ
    void setIdentity(const std::string& title);

    struct Position {
        int x = 0, y = 0;
        bool operator==(const Position&) const = default;
    };
    std::optional<Position> position() const; // 画面全体での位置

    // 今の位置を、ウィンドウマネージャーが移動時に送るのと同じ形で通知する。
    // yabridge はこの通知で Wine に位置を伝える。届かないと、クリックが別の場所に効く
    void announcePosition();

private:
    struct Connection;
    std::unique_ptr<Connection> connection;
    unsigned long window;
};

} // namespace pipopipo
