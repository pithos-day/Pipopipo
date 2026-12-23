# 音源

VST3 音源と SFZ 音源の入れ方。

## 置き場所

楽器・Wine prefix・yabridge は `~/.local/share/pipopipo` に置く。環境変数 `PIPOPIPO_HOME` に絶対パスを指定すると変えられる。`~/.wine` は使わない。

Linux 用の VST3 は `~/.vst3`、`/usr/lib/vst3`、`/usr/local/lib/vst3` から探す。

## Windows 用の音源

`scripts/setup-wine.sh` で専用の環境を作ってから、`scripts/install-plugin.sh` にインストーラー（`.exe`・`.msi`）か `.vst3` を渡す。

```sh
scripts/install-plugin.sh setup.exe
scripts/install-plugin.sh "Surge XT.vst3"
```

JUCE 製の音源の画面が止まらないよう、[DXVK](https://github.com/doitsujin/dxvk) も入れる。画面の表示には Vulkan が使える GPU とドライバーが必要になる。

yabridge は、Wine 9.22 以降に対応した開発版のビルドを固定して使う。配布元の自動ビルドは 2027 年 2 月 6 日に消える。その後に新しく環境を作るには、`~/.local/share/pipopipo/downloads` の yabridge の 2 つのファイルを写すか、`scripts/setup-wine.sh` で固定しているビルドを更新する。

## SFZ

`add-sfz` は Windows 版の [sfizz](https://github.com/sfztools/sfizz-ui/releases) 1.2.3 を使う。先に `scripts/install-plugin.sh` で入れておく。

SFZ ファイルは場所だけを記録するので、登録した後に動かすと音が出なくなる。

書き出すときは、サンプルをすべてメモリに読み込む。sfizz に裏で読ませると、読み込みが間に合わず、音が途中で消えることがあるため。サンプルの大きい楽器（ピアノなど）では、同時に書き出すトラックごとに 1 GB 以上使うことがある。メモリが足りないときは `render` の `--jobs` を減らす。

## ログ

音源・Wine・yabridge の出力は `~/.local/share/pipopipo/logs/yabridge.log` に書く。起動するたびに消して書き直す。
