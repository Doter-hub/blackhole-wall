#!/usr/bin/env bash
# compila e installa sfondo e animazioni nella home (niente sudo)
set -euo pipefail
cd "$(dirname "$0")"; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
D=~/.local/share/blackhole; mkdir -p ~/.local/bin ~/Pictures/wallpapers "$D"
VP=$(pkg-config --variable=pkgdatadir wayland-protocols 2>/dev/null || echo /usr/share/wayland-protocols)/stable/viewporter/viewporter.xml
for x in layer-shell:layer-shell.xml viewporter:"$VP"; do
  wayland-scanner client-header "${x#*:}" "$B/${x%%:*}.h"; wayland-scanner private-code "${x#*:}" "$B/${x%%:*}.c"; gcc -O2 -c "$B/${x%%:*}.c" -o "$B/${x%%:*}.o"
done
g++ -O3 -Wall -o "$B/blackhole-term" -Wno-misleading-indentation blackhole-term.cpp $(pkg-config --cflags --libs freetype2 fontconfig) & P1=$!
g++ -O2 -Wall -Wno-misleading-indentation -I"$B" -o "$B/blackhole-open" blackhole-open.cpp "$B"/*.o $(pkg-config --cflags --libs wayland-client wayland-egl egl glesv2) & P2=$!
wait $P1; wait $P2
if [ ! -s "$D/dots.bin" ] || [ blackhole.cpp -nt "$D/dots.bin" ]; then
  g++ -O2 -o "$B/bh" blackhole.cpp; "$B/bh" 2560 1600 "$D/dots.bin" > "$B/w.ppm"
  ffmpeg -v error -y -i "$B/w.ppm" "$B/w.png"; mv "$B/w.png" ~/Pictures/wallpapers/blackhole.png
fi
# gli altri tre sfondi (serve python con numpy). La luna parte da una foto di mani: MANI=immagine.jpg
MANI=${MANI:-$HOME/sfondi/1000090643.jpg}; Q=(); for n in morte-nera luna vortice; do [[ $n == luna && ! -s $MANI ]] && continue; [[ -s $D/$n.bin && ! sfondi.py -nt $D/$n.bin ]] || Q+=("$n"); done
if ((${#Q[@]})); then
  g++ -O2 -o "$B/punti" punti.cpp; python3 sfondi.py "$B" "$MANI" "${Q[@]}"
  for n in "${Q[@]}"; do [[ $n == vortice ]] || "$B/punti" "$B/$n.f32" 2560 1600 "$B/$n.bin" > "$B/$n.ppm"; ffmpeg -v error -y -i "$B/$n.ppm" "$B/$n.png"; mv "$B/$n.png" ~/Pictures/wallpapers/; mv "$B/$n.bin" "$D/"; done
  if [[ -s $B/luna-dietro.f32 ]]; then for n in dietro spicchio; do "$B/punti" "$B/luna-$n.f32" 2560 1600 "$B/luna-$n.bin" > /dev/null; done; cat "$B/luna-dietro.bin" "$B/luna-spicchio.bin" > "$D/luna2.bin"; fi
fi
for b in blackhole-term blackhole-open; do install -m755 "$B/$b" ~/.local/bin/$b.new; mv ~/.local/bin/$b.new ~/.local/bin/$b; done
mkdir -p ~/.config/fastfetch; cp fastfetch/blackhole.jsonc ~/.config/fastfetch/; cp start.sh "$D/start.sh"; install -m755 sfondo ~/.local/bin/sfondo
