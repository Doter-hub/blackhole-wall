# blackhole-wall

**Uno sfondo con un buco nero che si sveglia e costruisce il terminale.** Premi `Super+Q`: il buco nero sul desktop si mette in moto, collassa, esplode, e i suoi puntini diventano le scritte di una nuova finestra kitty.

[English](README.md) · **Italiano**

![Due buchi neri si fondono, esplodono e diventano un terminale](docs/demo.gif)

Per Hyprland, o un altro compositor Wayland con `wlr-layer-shell` (provato solo su Hyprland).

- **Lo sfondo** è disegnato da zero da [`blackhole.cpp`](blackhole.cpp), che calcola il percorso della luce attorno al buco nero e lo trasforma in circa 60.000 puntini.
- **Quattro animazioni di apertura**, a caso e mai due uguali di fila: collasso, fusione con un secondo buco nero, getti, caduta.
- **Tre scene nel terminale** con le informazioni del sistema, al posto del solito logo di fastfetch.

![Le tre scene del terminale](docs/scenes.png)

Il terminale si apre subito sotto l'animazione. Premi di nuovo `Super+Q` per saltarla.

## Installazione

```bash
sudo pacman -S --needed base-devel wayland wayland-protocols libglvnd freetype2 fontconfig \
  ffmpeg kitty fastfetch awww ttf-cascadia-code-nerd
git clone https://github.com/Doter-hub/blackhole-wall.git
cd blackhole-wall
./build.sh
```

Si installa tutto nella tua home, senza sudo. Poi imposta lo sfondo `~/Pictures/wallpapers/blackhole.png`, collega `Super+Q` e aggiungi una riga a `~/.bashrc`: le righe da copiare sono nel [README inglese](README.md#install), insieme ai limiti noti.

## Licenza

[MIT](LICENSE). Fatto con l'aiuto di Claude Code.
