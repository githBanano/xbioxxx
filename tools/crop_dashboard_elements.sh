#!/usr/bin/env bash
set -euo pipefail

SRC="${1:-assets/reference}"
OUT="${2:-build/dashboard-elements}"
mkdir -p "$OUT"/{chrome,tiles,manifests}
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# Normalize every reference to the same 1280x720 coordinate space before
# extracting independent UI pieces. This avoids out-of-bounds crops when a
# source site serves a differently sized copy of the same screenshot.
for source in home.png bing.png social.jpg video.jpg games.jpg apps.jpg settings.jpg; do
  [[ -s "$SRC/$source" ]] || { echo "Missing reference image: $SRC/$source" >&2; exit 1; }
  convert "$SRC/$source" -auto-orient -resize '1280x720!' -colorspace sRGB "$TMP/${source%.*}.png"
done

crop() {
  local file="$1" name="$2" geometry="$3"
  convert "$TMP/$file.png" -crop "$geometry" +repage "$OUT/$name.png"
  test -s "$OUT/$name.png"
}

crop home chrome/home-header '1280x175+0+0'
crop home chrome/home-account '300x110+950+0'
crop home chrome/home-navigation '1100x70+20+105'
crop bing tiles/bing-search '802x85+307+327'
crop home tiles/home-left-1 '186x132+224+178'
crop home tiles/home-left-2 '186x132+224+310'
crop home tiles/home-left-3 '186x132+224+442'
crop home tiles/home-feature '468x263+410+178'
crop home tiles/home-right-1 '182x131+878+178'
crop home tiles/home-right-2 '182x131+878+310'
crop home tiles/home-bottom-1 '233x133+410+441'
crop home tiles/home-bottom-2 '235x133+643+441'
crop social tiles/social-1 '149x101+213+219'
crop social tiles/social-2 '149x101+213+320'
crop social tiles/social-3 '149x101+213+421'
crop video tiles/video-1 '147x150+235+223'
crop video tiles/video-2 '147x150+235+373'
crop video tiles/video-feature '308x300+383+223'
crop video tiles/video-4 '149x150+692+223'
crop video tiles/video-5 '198x150+842+223'
crop video tiles/video-6 '149x149+692+374'
crop games tiles/games-1 '154x151+258+220'
crop games tiles/games-2 '154x150+258+372'
crop games tiles/games-feature '400x302+413+220'
crop games tiles/games-4 '200x151+814+220'
crop games tiles/games-5 '200x150+814+372'
crop apps tiles/apps-1 '154x150+237+220'
crop apps tiles/apps-2 '154x151+237+371'
crop apps tiles/apps-feature '299x302+393+220'
crop apps tiles/apps-4 '149x150+693+220'
crop apps tiles/apps-5 '198x150+843+220'
crop apps tiles/apps-6 '149x151+693+371'
crop apps tiles/apps-7 '198x151+843+371'
crop settings tiles/settings-1 '150x151+337+220'
crop settings tiles/settings-2 '150x151+488+220'
crop settings tiles/settings-3 '150x151+639+220'
crop settings tiles/settings-4 '150x151+790+220'
crop settings tiles/settings-5 '150x151+337+372'
crop settings tiles/settings-6 '150x151+488+372'
crop settings tiles/settings-7 '150x151+639+372'
crop settings tiles/settings-8 '150x151+790+372'

cat > "$OUT/manifests/README.md" <<'EOF'
# Cropped Metro dashboard elements

Each PNG is an independent crop from the credited 2011 dashboard reference
screenshots. All source images are normalized to 1280x720 before cropping.
Names follow the dashboard focus order. Crops remain reference-derived artwork,
not original Microsoft source files.
EOF
count="$(find "$OUT" -type f -name '*.png' | wc -l)"
test "$count" -eq 40
echo "Created $count separate dashboard crops."
