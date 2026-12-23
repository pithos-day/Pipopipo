#include "host/environment.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string>

namespace pipopipo {
namespace fs = std::filesystem;
namespace {

std::string variable(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr ? value : "";
}

void set(const char* name, const std::string& value) {
    if (setenv(name, value.c_str(), 1) != 0)
        throw std::runtime_error(std::string("環境変数を設定できません: ") + name);
}

// ALSA の既定の出力が PipeWire に繋がっていない環境でも、普段と同じ出力先で試奏できるようにする
void preferPipeWire() {
    const fs::path base = "/usr/share/alsa/alsa.conf";
    const fs::path directory = "/usr/share/alsa/alsa.conf.d";
    const auto plugin = directory / "50-pipewire.conf";
    const auto fallback = directory / "99-pipewire-default.conf";
    if (variable("ALSA_CONFIG_PATH").empty() && fs::exists(base) && fs::exists(plugin) &&
        fs::exists(fallback))
        set("ALSA_CONFIG_PATH", base.string() + ":" + plugin.string() + ":" + fallback.string());
}

} // namespace

fs::path homeDirectory() {
    if (const fs::path home = variable("PIPOPIPO_HOME"); !home.empty()) {
        if (!home.is_absolute())
            throw std::runtime_error("PIPOPIPO_HOME は絶対パスで指定してください: " + home.string());
        return home;
    }
    if (const fs::path data = variable("XDG_DATA_HOME"); data.is_absolute())
        return data / "pipopipo";
    const fs::path user = variable("HOME");
    if (!user.is_absolute())
        throw std::runtime_error("HOME が設定されていません");
    return user / ".local/share/pipopipo";
}

void prepareEnvironment(const fs::path& home) {
    preferPipeWire();
    set("WINEPREFIX", home / "prefix");
    set("WINEDLLOVERRIDES", "winemenubuilder.exe=d;mscoree=d;mshtml=d");
    if (variable("WINEDEBUG").empty())
        set("WINEDEBUG", "-all");
    // yabridge の本体は $XDG_DATA_HOME/yabridge から探される
    set("XDG_DATA_HOME", home);
    // yabridge は音源を起動するたびに memlock の警告などをデスクトップ通知で出し、止める設定がない。
    // D-Bus に繋がらないようにして、通知の代わりに下のログへ書かせる
    set("DBUS_SESSION_BUS_ADDRESS", "disabled:");
    // 音源と Wine の出力が端末に混ざらないよう、ログはファイルに分ける
    const auto log = home / "logs/yabridge.log";
    fs::create_directories(log.parent_path());
    std::error_code ignored;
    fs::remove(log, ignored);
    set("YABRIDGE_DEBUG_FILE", log);
}

} // namespace pipopipo
