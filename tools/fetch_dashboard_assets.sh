#!/usr/bin/env bash
set -euo pipefail
out="${1:-build/dashboard-assets}"
mkdir -p "$out"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

fetch() {
  local name="$1" url="$2"
  echo "Fetching original Xbox 360 Metro screenshot: $name"
  curl -fL --retry 3 --connect-timeout 20 "$url" -o "$tmp/$name.source"
  identify "$tmp/$name.source" >/dev/null
  convert "$tmp/$name.source" -auto-orient -resize '1280x720^' -gravity center -extent 1280x720 -type TrueColor "BMP3:$out/$name.bmp"
  test -s "$out/$name.bmp"
}

fetch home 'https://img-cdn.tnwcdn.com/image?fit=1280%2C720&signature=1b034da7c7da4b25ce9adb2f59b3dc86&url=https%3A%2F%2Fcdn0.tnwcdn.com%2Fwp-content%2Fblogs.dir%2F1%2Ffiles%2F2011%2F11%2Fimage.jpeg'
fetch social 'https://cdn.prod.website-files.com/67fd668f758dd19469aa48ca/67fd668f758dd19469aa80fb_10532-8130.png'
fetch video 'https://cdn.lesnumeriques.com/optim/news/22/22326/XBOX_Dashboard_Metro_02__1200_900__overflow.jpg'
fetch games 'https://www.co-optimus.com/images/gallery/6526xDSC_0013.JPG'
fetch music 'https://jo.imguol.com/album/tematicos/xbox_dash_f_005.jpg'
fetch apps 'https://cdn.lesnumeriques.com/optim/news/22/22326/XBOX_Dashboard_Metro_02__1200_678__overflow.jpg'
fetch settings 'https://cdn.prod.website-files.com/654c1a21d7927473aecf5875/65bd86c7c34a1734a4a5aa8f_10588-9303.png'

echo "Metro screenshot assets ready:"
ls -lh "$out"
