#!/usr/bin/env bash
# 専用の Wine prefix と yabridge を $PIPOPIPO_HOME (既定 ~/.local/share/pipopipo) に用意する。
# 何度実行してもよい。既存の prefix や ~/.wine には触れない
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/env.sh"

# yabridge の最新リリース (5.1.1) は Wine 9.22 以降で動かないため、master の自動ビルドを固定して使う
YABRIDGE_RUN=42525811143
YABRIDGE_BUILD=5.1.1-72-g7529c2d6
YABRIDGE_SHA256=7bcaf5259318181a1de61bd62b398122cc2b4e6a137d5c734e998bbb83576136
YABRIDGECTL_SHA256=31eedb2b5a75918038ab53019da9020dc97f0038ee0cb0a9e4a9938942b6fb1c
# Wine 標準の dxgi は画面の更新待ち (WaitForVBlank) が未実装で、JUCE 製の音源の画面が最初の 1 枚で止まる
DXVK_VERSION=3.2.1
DXVK_SHA256=18798917339c189a6b310f7f72a52fb85bbffc3b2c947b7934b5d271e522405c
DOWNLOADS="$PIPOPIPO_HOME/downloads"

for cmd in wine wineboot wineserver curl tar sha256sum; do
  command -v "$cmd" >/dev/null || { echo "$cmd が見つかりません" >&2; exit 1; }
done
version="$(wine --version)"
major="${version#wine-}"
major="${major%%.*}"
if [ "$major" -lt 11 ]; then
  echo "Wine 11 以降が必要です (現在: $version)" >&2
  exit 1
fi

mkdir -p "$DOWNLOADS" "$PIPOPIPO_HOME/home"

verify() {
  echo "$2  $DOWNLOADS/$1" | sha256sum --check --quiet
}

fetch_yabridge() {
  local name="$1" file="$DOWNLOADS/$1"
  if [ ! -f "$file" ]; then
    command -v gh >/dev/null || { echo "$file がなく、取得に使う gh も見つかりません" >&2; exit 1; }
    echo "取得中: $name"
    local tmp
    tmp="$(mktemp -d "$DOWNLOADS/tmp.XXXXXX")"
    # 自動ビルドは期限が来ると消える。消えた後は手元の downloads/ から写すか、固定するビルドを更新する
    gh run download "$YABRIDGE_RUN" -R robbert-vdh/yabridge -n "$name" -D "$tmp"
    mv "$tmp/$name" "$file"
    rmdir "$tmp"
  fi
  verify "$name" "$2"
}

fetch_yabridge "yabridge-$YABRIDGE_BUILD.tar.gz" "$YABRIDGE_SHA256"
fetch_yabridge "yabridgectl-$YABRIDGE_BUILD.tar.gz" "$YABRIDGECTL_SHA256"
dxvk="dxvk-$DXVK_VERSION.tar.gz"
if [ ! -f "$DOWNLOADS/$dxvk" ]; then
  echo "取得中: $dxvk"
  curl -fsSL -o "$DOWNLOADS/$dxvk.part" \
    "https://github.com/doitsujin/dxvk/releases/download/v$DXVK_VERSION/$dxvk"
  mv "$DOWNLOADS/$dxvk.part" "$DOWNLOADS/$dxvk"
fi
verify "$dxvk" "$DXVK_SHA256"
tar -C "$PIPOPIPO_HOME" -xzf "$DOWNLOADS/yabridge-$YABRIDGE_BUILD.tar.gz"
tar -C "$PIPOPIPO_HOME" -xzf "$DOWNLOADS/yabridgectl-$YABRIDGE_BUILD.tar.gz"

if [ ! -f "$PIPOPIPO_HOME/prefix/system.reg" ]; then
  echo "Wine prefix を作成中: $PIPOPIPO_HOME/prefix"
  in_prefix wineboot -i >/dev/null 2>&1
  in_prefix wineserver -w
fi

windows="$PIPOPIPO_HOME/prefix/drive_c/windows"
for dll in d3d10core d3d11 dxgi; do
  tar -xzOf "$DOWNLOADS/$dxvk" "dxvk-$DXVK_VERSION/x64/$dll.dll" >"$windows/system32/$dll.dll"
  tar -xzOf "$DOWNLOADS/$dxvk" "dxvk-$DXVK_VERSION/x32/$dll.dll" >"$windows/syswow64/$dll.dll"
  in_prefix wine reg add 'HKCU\Software\Wine\DllOverrides' /v "$dll" /d native /f >/dev/null 2>&1
done
in_prefix wineserver -w

# Wine は Documents などをホームへのリンクにする。プラグインがホームに書き込まないよう実体に置き換える
for user_dir in "$PIPOPIPO_HOME"/prefix/drive_c/users/*/; do
  find "$user_dir" -maxdepth 1 -type l -lname "$HOME*" | while IFS= read -r link; do
    unlink "$link"
    mkdir "$link"
  done
done

mkdir -p "$WIN_VST3_DIR"
sync_plugins add "$WIN_VST3_DIR"
sync_plugins sync
echo "完了: $PIPOPIPO_HOME"
