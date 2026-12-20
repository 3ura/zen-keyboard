# ZEN ファームウェア 個人用 MOD

このリポジトリは、ZEN ファームウェアの個人用・非公式 MOD です。E24-GH の公式ファームウェアではありません。
この MOD についての問い合わせは、E24-GH ではなくこのリポジトリへお願いします。

元のファームウェアの説明は [README.md](README.md) を見てください。この MOD でも、キー配置などの設定には ZEN Configurator をそのまま使えます。

## 追加した機能

### K+L でスクロール
K と L を同時に押したままボールを転がすと、スクロールします。離すと、元のカーソル操作に戻ります。

### トラックボールのジェスチャー
I と O を同時に押したまま、ボールを上下左右に軽く弾くと、方向ごとのショートカットが送られます。

| 方向 | キー | macOS での動き |
| --- | --- | --- |
| 上 | Ctrl+↓ | アプリ表示 |
| 下 | Ctrl+↑ | Mission Control |
| 左 | Ctrl+→ | 右のデスクトップへ |
| 右 | Ctrl+← | 左のデスクトップへ |

ジェスチャーの間は、カーソルは動きません。

### 精密モード
レイヤー7に入っている間、ボールの動きが 1/4 になります。
レイヤー7に入るキーは、ZEN Configurator で好きなキーに割り当ててください（「押すたびに、レイヤー7 のオン/オフ」または「押している間だけ、レイヤー7」）。

### スクロールの軸ロック
スクロール中の斜めのぶれを抑え、縦または横にそろえます。設定は要りません。

## 書き込み方
1. このリポジトリの Actions から、最新の `firmware` をダウンロードします
2. 元の README.md の「書き込むファイル」と同じように、右手用と左手用の UF2 ファイルを書き込みます

公式の配布 ZIP を書き込むと、この MOD の機能は消えます。

## 変更したファイル
- `config/keymap.keymap` — コンボ、レイヤー7、ボールのレイヤー別の処理、ジェスチャーの割り当て
- `config/west.yml` — kot149/zmk-mouse-gesture を追加
- `boards/shields/zen/zen_right.overlay`、`snippets/input-trackball-pmw3610/input-trackball-pmw3610.overlay` — ボールの処理の並びにジェスチャーを1行追加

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
