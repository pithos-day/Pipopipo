#!/usr/bin/env bash
# Windows 用の VST3 音源を専用 prefix に入れる
# 使い方: install-plugin.sh <インストーラー.exe|.msi|プラグイン.vst3> [インストーラーの引数...]
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/env.sh"

[ $# -ge 1 ] || { sed -n '2,3s/^# //p' "$0" >&2; exit 2; }
[ -f "$PIPOPIPO_HOME/prefix/system.reg" ] || { echo "先に scripts/setup-wine.sh を実行してください" >&2; exit 1; }
source_path="$(realpath -e "$1")"
shift

case "${source_path,,}" in
  *.vst3) cp -r "$source_path" "$WIN_VST3_DIR/" ;;
  *.msi) in_prefix wine msiexec /i "$source_path" "$@" ;;
  *.exe) in_prefix wine "$source_path" "$@" ;;
  *) echo "対応していない形式です: $source_path" >&2; exit 1 ;;
esac
in_prefix wineserver -w
sync_plugins sync
