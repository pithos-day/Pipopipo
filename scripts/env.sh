# 共通の設定。他のスクリプトから "$(dirname "${BASH_SOURCE[0]}")/env.sh" のように絶対パスで読み込む
# (`source env.sh` だと PATH 上の /usr/bin/env.sh が読まれることがある)
PIPOPIPO_HOME="${PIPOPIPO_HOME:-${XDG_DATA_HOME:-$HOME/.local/share}/pipopipo}"
case "$PIPOPIPO_HOME" in
  /*) ;;
  *) echo "PIPOPIPO_HOME は絶対パスで指定してください: $PIPOPIPO_HOME" >&2; exit 1 ;;
esac

YABRIDGE_DIR="$PIPOPIPO_HOME/yabridge"
WIN_VST3_DIR="$PIPOPIPO_HOME/prefix/drive_c/Program Files/Common Files/VST3"

# Wine を使うコマンドは必ずこれを通す。WINEPREFIX を渡し忘れて ~/.wine を触る事故を防ぐ
in_prefix() {
  env WINEPREFIX="$PIPOPIPO_HOME/prefix" \
    WINEDEBUG="${WINEDEBUG:--all}" \
    WINEDLLOVERRIDES="winemenubuilder.exe=d;mscoree=d;mshtml=d" \
    XDG_DATA_HOME="$PIPOPIPO_HOME" \
    "$@"
}

# yabridgectl は $HOME と XDG_* に書くため、本物の ~/.vst3 を触らないよう付け替える
sync_plugins() {
  in_prefix env HOME="$PIPOPIPO_HOME/home" XDG_CONFIG_HOME="$PIPOPIPO_HOME/home/.config" \
    "$PIPOPIPO_HOME/yabridgectl/yabridgectl" "$@"
}
