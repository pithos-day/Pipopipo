#pragma once

#include <string>

namespace pipopipo {

// JUCE が設定しない _NET_WM_NAME と WM_CLASS を補う。
// ないと、niri などでタイトルとアプリ ID が空になる。表示する前に呼ぶ
void setWindowIdentity(unsigned long window, const std::string& title);

} // namespace pipopipo
