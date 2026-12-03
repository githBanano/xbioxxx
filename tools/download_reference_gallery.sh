#!/usr/bin/env bash
set -euo pipefail

OUT="${1:-build/reference-gallery}"
mkdir -p "$OUT"
UA="Mozilla/5.0 (compatible; Xbox360OS-ReferenceCollector/1.0)"

download() {
  local name="$1" url="$2"
  echo "Downloading $name"
  curl --fail --location --silent --show-error --retry 3 --retry-delay 2 \
    --user-agent "$UA" "$url" -o "$OUT/$name"
  test -s "$OUT/$name"
  file "$OUT/$name"
}

# Historical photographs/screenshots of the 2011 Xbox 360 Metro dashboard.
# These are reference-only; original artwork and screenshots remain with their owners.
download "metro-home-thenextweb.jpg" "https://img-cdn.tnwcdn.com/image?fit=1280%2C720&signature=1b034da7c7da4b25ce9adb2f59b3dc86&url=https%3A%2F%2Fcdn0.tnwcdn.com%2Fwp-content%2Fblogs.dir%2F1%2Ffiles%2F2011%2F11%2Fimage.jpeg"
download "metro-social-cooptimus.jpg" "https://www.co-optimus.com/images/gallery/6524xDSC_0011.JPG"
download "metro-games-cooptimus.jpg" "https://www.co-optimus.com/images/gallery/6526xDSC_0013.JPG"
download "metro-home-lesnumeriques.jpg" "https://cdn.lesnumeriques.com/optim/news/22/22326/XBOX_Dashboard_Metro_02__1200_678__overflow.jpg"
download "metro-games-softpedia.jpg" "https://news-cdn.softpedia.com/images/news2/Download-the-New-Xbox-360-Dashboard-Update-For-Free-Today-2.jpg"

cat > "$OUT/SOURCES.md" <<'EOF'
# Xbox 360 Metro dashboard reference gallery

Reference-only historical screenshots. These are not Microsoft system files and are not claimed as original assets.

- metro-home-thenextweb.jpg — The Next Web, “Microsoft's New Xbox 360 Update Coming December 6”
- metro-social-cooptimus.jpg — Co-Optimus, “Xbox 360 Metro Dashboard Impressions and Video Tour”
- metro-games-cooptimus.jpg — Co-Optimus, same gallery
- metro-home-lesnumeriques.jpg — Les Numériques, “Nouvelle interface XBOX 360 avec contrôle vocal”
- metro-games-softpedia.jpg — Softpedia, “Download the New Xbox 360 Dashboard Update For Free Today”

All screenshots, logos, game artwork, and trademarks remain the property of their respective owners.
EOF

echo "Downloaded $(find "$OUT" -maxdepth 1 -type f | wc -l) reference files:"
ls -lh "$OUT"
