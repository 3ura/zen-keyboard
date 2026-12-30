# ZEN ファームウェア 個人用 MOD

このリポジトリは、ZEN ファームウェアの個人用・非公式 MOD です。E24-GH の公式ファームウェアではありません。
この MOD についての問い合わせは、E24-GH ではなくこのリポジトリへお願いします。

元のファームウェアの説明は [README.md](README.md) を見てください。この MOD でも、キー配置などの設定には ZEN Configurator をそのまま使えます。

## 追加した機能

### トラックボールのジェスチャー
K と L を同時に押したまま、ボールを上下左右に軽く弾くと、方向ごとのショートカットが送られます。

| 方向 | キー | macOS での動き |
| --- | --- | --- |
| 上 | Ctrl+↑ | Mission Control |
| 下 | Ctrl+↓ | アプリ表示 |
| 左 | Ctrl+→ | 右のデスクトップへ |
| 右 | Ctrl+← | 左のデスクトップへ |

ジェスチャーの間は、カーソルは動きません。

### 精密モード
レイヤー7に入っている間、ボールの動きが 1/4 になります。
レイヤー7に入るキーは、ZEN Configurator で好きなキーに割り当ててください（「押すたびに、レイヤー7 のオン/オフ」または「押している間だけ、レイヤー7」）。

### スクロールの軸ロック
スクロール中の斜めのぶれを抑え、縦または横にそろえます。設定は要りません。

### 繰り返しキー
D と F を同時に短く押すと、直前に打ったキーをもう一度送ります。
同時に押したままにすると、その間だけレイヤー2になります。

### 長押しの誤入力防止
「短押しで文字、長押しでレイヤーや別のキー」のキーで、速く打ったときに意図しない側が出にくいように判定を変えています。設定は要りません。

- 押している間に、別のキーを押して離すと、0.2秒たっていなくても長押しになります
- 同じキーを短押しした直後（0.2秒以内）にもう一度押すと、長押しにならず、文字が続けて入力されます
- 長押しでレイヤーに入るキーは、直前のキーから0.15秒以内に押すと、必ず文字になります

## 書き込み方
1. このリポジトリの [Releases](../../releases/latest) から、最新版の UF2 ファイルをダウンロードします（標準構成なら右手 `zen_right_trackball_pmw3610_central.uf2` と左手 `zen_left_peripheral.uf2`）
2. 元の README.md の「書き込むファイル」と同じように、右手用と左手用の UF2 ファイルを書き込みます

公式の配布 ZIP を書き込むと、この MOD の機能は消えます。

## 自動化
`.github/workflows/mod-automation.yml` が、次のことを自動で行います。

- 毎朝6時（日本時間）に公式の更新を確かめ、あれば取り込んでビルドします。結果は「upstream-sync」ラベルの課題（Issue）に書きます
- ビルドが通るたびに、UF2 ファイルを Releases に置きます

公式の変更とこの MOD がぶつかったときや、公式が `.github/workflows/` を変えたときは、自動では取り込まず、課題でそう知らせます。

## 変更したファイル
- `config/keymap.keymap` — コンボ、長押しの判定、繰り返しキー、レイヤー7、ボールのレイヤー別の処理、ジェスチャーの割り当て
- `config/west.yml` — kot149/zmk-mouse-gesture を追加
- `boards/shields/zen/zen_right.overlay`、`snippets/input-trackball-pmw3610/input-trackball-pmw3610.overlay` — ボールの処理の並びにジェスチャーを1行追加
- `.github/workflows/mod-automation.yml`、`.github/scripts/mod-release.sh` — 自動化（新しいファイル）

変更箇所には `MOD:` のコメントを付けています。

## 謝辞

この MOD は、次のリポジトリのおかげで作れました。ありがとうございます。

### 元にしたもの
- [E24-GH/zen-keyboard](https://github.com/E24-GH/zen-keyboard) — ZEN のファームウェアと ZEN Configurator。この fork の元
- [ZMK Firmware](https://github.com/zmkfirmware/zmk) — キーボードのファームウェアの土台

### 組み込んだ部品
- [kot149/zmk-mouse-gesture](https://github.com/kot149/zmk-mouse-gesture) — トラックボールのジェスチャーの認識
- [kot149/zmk-scroll-snap](https://github.com/kot149/zmk-scroll-snap) — スクロールの軸ロック

各部品の使用許諾は、それぞれのリポジトリに従います。
