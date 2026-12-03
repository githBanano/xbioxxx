#!/usr/bin/env bash
set -euo pipefail
out="${1:-build/dashboard-assets}"
mkdir -p "$out"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

to_bmp() {
  local src="$1" name="$2"
  convert "$src" -auto-orient -resize '1280x720' -background '#242628' -gravity center -extent 1280x720 -type TrueColor "BMP3:$out/$name.bmp"
  test -s "$out/$name.bmp"
}

# The Metro segment of the Xbox 360 dashboard compilation used as the
# reference in this project (07:23–08:00). Extract one real frame per hub.
if command -v yt-dlp >/dev/null 2>&1 && command -v ffmpeg >/dev/null 2>&1; then
  echo "Extracting actual Metro dashboard frames from the reference video..."
  if yt-dlp --no-playlist --download-sections '*00:07:23-00:08:00' \
      --force-keyframes-at-cuts -f 'bv*[height<=720]/b[height<=720]' \
      --merge-output-format mp4 -o "$tmp/reference.%(ext)s" \
      'https://www.youtube.com/watch?v=rmUQXSfUcnc'; then
    video="$(find "$tmp" -maxdepth 1 -type f -name 'reference.*' ! -name '*.json' | head -n1)"
    if [ -n "$video" ] && [ -s "$video" ]; then
      names=(home social video games music apps settings)
      times=(1 6 11 16 21 26 31)
      ok=1
      for i in "${!names[@]}"; do
        if ! ffmpeg -hide_banner -loglevel error -ss "${times[$i]}" -i "$video" -frames:v 1 "$tmp/${names[$i]}.png" -y ||
           [ ! -s "$tmp/${names[$i]}.png" ]; then
          ok=0
          break
        fi
        to_bmp "$tmp/${names[$i]}.png" "${names[$i]}"
      done
      if [ "$ok" -eq 1 ]; then
        echo "Dashboard frames extracted from the reference video."
        exit 0
      fi
    fi
  fi
  echo "Video extraction failed; using archived Metro screenshots instead."
fi

fetch() {
  local name="$1" url="$2"
  echo "Fetching archived Xbox 360 Metro screenshot: $name"
  curl -fL --retry 3 --connect-timeout 20 "$url" -o "$tmp/$name.source"
  identify "$tmp/$name.source" >/dev/null
  to_bmp "$tmp/$name.source" "$name"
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
