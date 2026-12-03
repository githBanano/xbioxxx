#!/usr/bin/env bash
set -euo pipefail

SRC="${1:-assets/reference}"
OUT="${2:-build/dashboard-elements}"
mkdir -p "$OUT"/{chrome,tiles,manifests}

crop() {
  local file="$1" name="$2" geometry="$3"
  if [[ ! -s "$SRC/$file" ]]; then
    echo "Missing reference image: $SRC/$file" >&2
    return 1
  fi
  convert "$SRC/$file" -auto-orient -crop "$geometry" +repage "$OUT/$name.png"
  test -s "$OUT/$name.png"
}

# All coordinates use the 1280x720 reference canvas used by the kernel UI.
# The crop rectangles match the tile hit regions in src/kernel.c.
crop home.png chrome/home-header '1280x175+0+0'
crop home.png chrome/home-account '300x110+950+0'
crop home.png chrome/home-navigation '1100x70+20+105'
crop bing.png tiles/bing-search '802x85+307+327'

# HOME: three small tiles on the left, large feature tile, and four lower/right tiles.
crop home.png tiles/home-left-1 '186x132+224+178'
crop home.png tiles/home-left-2 '186x132+224+310'
crop home.png tiles/home-left-3 '186x132+224+442'
crop home.png tiles/home-feature '468x263+410+178'
crop home.png tiles/home-right-1 '182x131+878+178'
crop home.png tiles/home-right-2 '182x131+878+310'
crop home.png tiles/home-bottom-1 '233x133+410+441'
crop home.png tiles/home-bottom-2 '235x133+643+441'

# SOCIAL.
crop social.jpg tiles/social-1 '149x101+213+219'
crop social.jpg tiles/social-2 '149x101+213+320'
crop social.jpg tiles/social-3 '149x101+213+421'

# VIDEO.
crop video.jpg tiles/video-1 '147x150+235+223'
crop video.jpg tiles/video-2 '147x150+235+373'
crop video.jpg tiles/video-feature '308x300+383+223'
crop video.jpg tiles/video-4 '149x150+692+223'
crop video.jpg tiles/video-5 '198x150+842+223'
crop video.jpg tiles/video-6 '149x149+692+374'

# GAMES.
crop games.jpg tiles/games-1 '154x151+258+220'
crop games.jpg tiles/games-2 '154x150+258+372'
crop games.jpg tiles/games-feature '400x302+413+220'
crop games.jpg tiles/games-4 '200x151+814+220'
crop games.jpg tiles/games-5 '200x150+814+372'

# APPS.
crop apps.jpg tiles/apps-1 '154x150+237+220'
crop apps.jpg tiles/apps-2 '154x151+237+371'
crop apps.jpg tiles/apps-feature '299x302+393+220'
crop apps.jpg tiles/apps-4 '149x150+693+220'
crop apps.jpg tiles/apps-5 '198x150+843+220'
crop apps.jpg tiles/apps-6 '149x151+693+371'
crop apps.jpg tiles/apps-7 '198x151+843+371'

# SETTINGS.
crop settings.jpg tiles/settings-1 '150x151+337+220'
crop settings.jpg tiles/settings-2 '150x151+488+220'
crop settings.jpg tiles/settings-3 '150x151+639+220'
crop settings.jpg tiles/settings-4 '150x151+790+220'
crop settings.jpg tiles/settings-5 '150x151+337+372'
crop settings.jpg tiles/settings-6 '150x151+488+372'
crop settings.jpg tiles/settings-7 '150x151+639+372'
crop settings.jpg tiles/settings-8 '150x151+790+372'

cat > "$OUT/manifests/README.md" <<'EOF'
# Cropped Xbox 360 Metro dashboard elements

Each PNG in chrome/ and tiles/ is an independently cropped visual reference.
The tile crop names correspond to the hit-box order used by the dashboard kernel.
Coordinates are based on a 1280x720 reference canvas. Crops are not claimed to be
original Microsoft source assets; they are derived from the credited screenshots
in assets/reference and retain their original copyright ownership.
EOF

count="$(find "$OUT" -type f -name '*.png' | wc -l)"
test "$count" -ge 30
echo "Created $count individual dashboard element crops in $OUT"
find "$OUT" -type f -name '*.png' -printf '%P %k KB\n' | sort
