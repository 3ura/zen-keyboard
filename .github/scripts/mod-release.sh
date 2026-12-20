#!/usr/bin/env bash
# MOD: ビルド(build.yml)の結果からリリースを作り、開いている取り込みの課題に知らせる。
# mod-automation.yml から呼ぶ。引数: ビルドの実行 ID
# 環境変数: GH_TOKEN, GH_REPO, LABEL
set -euo pipefail

run_id=$1
read -r sha conclusion run_url < <(gh run view "$run_id" --json headSha,conclusion,url \
  --jq '"\(.headSha) \(.conclusion) \(.url)"')
num=$(gh issue list --label "$LABEL" --state open --json number --jq '.[0].number // empty')

if [ "$conclusion" != "success" ]; then
  if [ -n "$num" ]; then
    gh issue comment "$num" --body "ビルドに失敗しました。リリースは作っていません。詳しくは ${run_url}"
  fi
  exit 0
fi

short=${sha:0:7}
tag="mod-$(TZ=Asia/Tokyo date +%Y%m%d)-${short}"

# 同じ変更のリリースが既にあれば作り直さない(知らせは書く)
if gh release view "$tag" >/dev/null 2>&1; then
  echo "$tag はもうあります"
else
  dir=$(mktemp -d)
  gh run download "$run_id" -n firmware -D "$dir"
  subject=$(gh api "repos/$GH_REPO/commits/$sha" --jq '.commit.message | split("\n")[0]')
  {
    echo "ZEN ファームウェアの個人用・非公式 MOD です。E24-GH の公式ファームウェアではありません。"
    echo
    echo "元になった変更: [\`${short}\`](https://github.com/${GH_REPO}/commit/${sha}) ${subject}"
    echo
    echo "標準構成なら、次の2つを書き込みます。"
    echo "- 右手: \`zen_right_trackball_pmw3610_central.uf2\`"
    echo "- 左手: \`zen_left_peripheral.uf2\`"
    echo
    echo "ほかの構成は README.md の「書き込むファイル」を見てください。機能の説明は FORK.md にあります。"
  } > "$dir/notes.md"
  gh release create "$tag" "$dir"/*.uf2 --target "$sha" --latest \
    --title "MOD $(TZ=Asia/Tokyo date +%Y-%m-%d) (${short})" --notes-file "$dir/notes.md"
fi
url=$(gh release view "$tag" --json url --jq .url)

if [ -n "$num" ]; then
  gh issue comment "$num" --body "ビルドが通りました。書き込むファイルはこちら: ${url}"
  gh issue close "$num"
fi
