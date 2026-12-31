#!/bin/sh
set -eu
cd "$(dirname "$0")"
kit="${1:?Indica el directorio del kit de la 1.75C}"
node --test test.mjs
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Pin to the source with verified readFlash support. Build locally. No CDN.
commit=a7d2f6ff48eafa1a51b13986d9ea4a975e565912
git init -q "$tmp/tool"
git -C "$tmp/tool" fetch -q --depth=1 https://github.com/espressif/esptool-js.git "$commit"
git -C "$tmp/tool" checkout -q --detach FETCH_HEAD
test "$(git -C "$tmp/tool" rev-parse HEAD)" = "$commit"
(cd "$tmp/tool" && npm ci --ignore-scripts && ./node_modules/.bin/patch-package && ./node_modules/.bin/tsc)
npm install --prefix "$tmp" --ignore-scripts --no-save esbuild@0.25.12
"$tmp/node_modules/.bin/esbuild" app.mjs --alias:espserial="$tmp/tool/lib/index.js" \
    --bundle --platform=browser --target=chrome120 --outfile="$tmp/app.js"
python3 prepare.py "$kit"
mv "$tmp/app.js" build/app.js
