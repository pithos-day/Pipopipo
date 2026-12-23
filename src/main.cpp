#include <CLI/CLI.hpp>

int main(int argc, char** argv) {
    CLI::App app{"AI が書いた譜面を VST 音源で鳴らすヘッドレス DAW"};
    app.set_version_flag("--version", PIPOPIPO_VERSION);
    app.require_subcommand(0, 1);
    CLI11_PARSE(app, argc, argv);
    return 0;
}
