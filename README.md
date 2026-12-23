# Pipopipo

AI が書いた譜面を VST 音源で鳴らし、WAV に書き出すヘッドレス DAW。Linux で動く。
Windows 用の VST3 も、専用の Wine prefix と yabridge を通して使える。
詳しくは[ドキュメント](docs/README.md)を参照。

## インストール

必要なもの: C++20 対応のコンパイラ、CMake 3.25 以降、Ninja、ALSA・X11・FreeType・Fontconfig の開発ファイル。Windows 用の音源を使うには Wine 11 以降と [gh](https://cli.github.com/)。MP3 を書き出すには ffmpeg。

```sh
ghq get https://github.com/pithos-day/Pipopipo
cd "$(ghq root)/github.com/pithos-day/Pipopipo"
cmake --preset release
cmake --build --preset release    # build/release/pipopipo ができる
scripts/setup-wine.sh             # Windows 用の音源を使う場合
```

## 使い方

```sh
pipopipo <コマンド> [引数]
```

| コマンド | 説明 |
| --- | --- |
| `plugins` | 使える VST3 を一覧にする |
| `add <名前> <音源>` | 音源を楽器として登録する |
| `add-sfz <名前> <SFZ ファイル>` | SFZ ファイルを sfizz で鳴らす楽器として登録する |
| `edit <名前> [--phrase <音名>...]` | 音源の画面を開き、試奏しながら音色を選んで保存する |
| `instruments` | 登録した楽器を一覧にする |
| `render <譜面> [-o <出力先>] [-j <数>]` | トラックごとの WAV と `mix.wav`、仕上げた FLAC と MP3 を書き出す（既定の出力先 `out`、同時に 4 トラック） |
| `check <譜面> <出力先> [--at <秒>,...]` | 書き出した音の音量・ノイズ・音程などを調べる |

- 譜面の書式は [docs/score.md](docs/score.md)、音源の入れ方は [docs/plugins.md](docs/plugins.md)、検査の見方は [docs/check.md](docs/check.md) を参照

例:

```sh
scripts/install-plugin.sh "Surge XT.vst3"    # Windows 用の音源を入れる
pipopipo add pad "Surge XT"                  # 楽器として登録する
pipopipo edit pad --phrase C3 G3 C4          # 音色を選ぶ
pipopipo render song.json -o out             # 書き出す
```

## 開発

```sh
ctest --preset release
```

## ライセンス

AGPL-3.0
