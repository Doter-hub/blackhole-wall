# blackhole-wall

**Quattro sfondi fatti di puntini che si svegliano e costruiscono il terminale.** Premi `Super+Q`: il buco nero sul desktop si mette in moto, collassa, esplode, e i suoi puntini diventano le scritte di una nuova finestra kitty. La Morte Nera, la luna e il vortice lo fanno a modo loro.

[English](README.md) · **Italiano**

![Due buchi neri si fondono, esplodono e diventano un terminale](docs/demo.gif)

Per Hyprland, o un altro compositor Wayland con `wlr-layer-shell` (provato solo su Hyprland).

- **Quattro sfondi** disegnati da zero dal codice: buco nero, Morte Nera, luna e vortice.
- **Sedici animazioni di apertura**, quattro per sfondo, a caso e mai due uguali di fila.
- **Sedici scene nel terminale** con le informazioni del sistema, quattro per sfondo, al posto del solito logo di fastfetch.

![Un'animazione per ogni sfondo: collasso, superlaser, anello, tornado](docs/themes.webp)

![Le sedici scene del terminale](docs/scenes.webp)

Il terminale si apre subito sotto l'animazione. Premi di nuovo `Super+Q` per saltarla.

## Installazione

```bash
sudo pacman -S --needed base-devel wayland wayland-protocols libglvnd freetype2 fontconfig \
  ffmpeg python-numpy kitty fastfetch awww ttf-cascadia-code-nerd
git clone https://github.com/Doter-hub/blackhole-wall.git
cd blackhole-wall
./build.sh
```

Si installa tutto nella tua home, senza sudo. Poi scegli lo sfondo con `~/.local/bin/sfondo` (a caso), `sfondo 1..4` o `sfondo predefinito 1..4`, collega `Super+Q` e aggiungi una riga a `~/.bashrc`: le righe da copiare sono nel [README inglese](README.md#install), insieme ai limiti noti.

## Licenza

[MIT](LICENSE). Fatto con l'aiuto di Claude Code.

La Morte Nera è un disegno da fan, non ufficiale. Star Wars è di Lucasfilm e Disney, che non c'entrano con questo progetto.
