#!/usr/bin/env bash
set -euo pipefail
out="${1:-build/dashboard-assets}"
mkdir -p "$out"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

to_bmp() {
  local src="$1" name="$2" geometry="$3"
  convert "$src" -auto-orient -resize "$geometry!" -type TrueColor "BMP3:$out/$name.bmp"
  test -s "$out/$name.bmp"
}

# These are actual 2011 Xbox 360 Metro dashboard reference captures.
# Source: ZivvoZ/DashX360 (reference layouts); original Xbox/game artwork
# remains the property of its respective rights holders.
to_bmp assets/reference/bing.png bing 1280x720
to_bmp assets/reference/home.png home 1280x720
to_bmp assets/reference/social.jpg social 1280x720
to_bmp assets/reference/video.jpg video 1280x720
to_bmp assets/reference/games.jpg games 1280x720
to_bmp assets/reference/apps.jpg apps 1280x720
to_bmp assets/reference/settings.jpg settings 1280x720
# The reference pack does not include a separate Music hub capture; use the
# same original Metro home capture until a dedicated music screen is added.
to_bmp assets/reference/home.png music 1280x720

# Recreate the startup sequence from the bundled reference boot clip.
# 24 frames at 4 fps; the kernel presents them with PIT-based timing.
ffmpeg -hide_banner -loglevel error -stream_loop -1 \
  -i assets/reference/boot-screen.mp4 \
  -vf 'fps=4,scale=640:360' -frames:v 24 "$tmp/boot%02d.png" -y
for i in $(seq -w 1 24); do
  index=$(printf "%02d" "$((10#$i - 1))")
  to_bmp "$tmp/boot$i.png" "boot$index" 640x360
done

test "$(find "$out" -maxdepth 1 -name '*.bmp' | wc -l)" -eq 32
echo "Bundled Metro captures and boot frames:"
ls -lh "$out"
