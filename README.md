# blackhole-wall

**Four dot-art wallpapers that wake up and build your terminal.** Press `Super+Q`: the black hole on the desktop starts moving, collapses, explodes, and its dots land as the text of a new kitty window. The Death Star, the moon and the vortex do it their own way.

**English** · [Italiano](README.it.md)

![Two black holes merge, explode and become a terminal](docs/demo.gif)

For Hyprland, or another Wayland compositor with `wlr-layer-shell` (only Hyprland is tested).

## What's inside

- **Four wallpapers**, all drawn from scratch by code. [`blackhole.cpp`](blackhole.cpp) traces light around a non-rotating black hole and turns it into about 60,000 dots; [`sfondi.py`](sfondi.py) makes the other three.
- **Sixteen opening animations**, four per wallpaper, picked at random and never the same twice in a row.
- **Sixteen terminal scenes** with your system info, four per wallpaper, replacing the usual fastfetch logo. They keep moving for about a minute, then stop.

![One animation for each wallpaper: collapse, superlaser, ring, tornado](docs/themes.webp)

| Wallpaper | Opening animations |
|---|---|
| 1 Black hole | collapse, merger with a second one, jets, falling in |
| 2 Death Star | superlaser on a planet, reactor explosion, shot at the screen, hyperspace |
| 3 Moon | crushed to a point, turned to sand, thrown at you, unrolled into a ring |
| 4 Vortex | sucked in, currents, gyroscope, tornado |

![The sixteen terminal scenes](docs/scenes.webp)

The terminal opens at once underneath and the animation only covers it, so you never lose it. Press `Super+Q` again to skip the animation.

## Requirements

On Arch Linux:

```bash
sudo pacman -S --needed base-devel wayland wayland-protocols libglvnd freetype2 fontconfig \
  ffmpeg python-numpy kitty fastfetch awww ttf-cascadia-code-nerd
```

## Install

```bash
git clone https://github.com/Doter-hub/blackhole-wall.git
cd blackhole-wall
./build.sh
```

It compiles, draws the wallpapers and installs into your home, without sudo. It takes about a minute. Then:

1. **Choose the wallpaper.** `sfondo` sets it with awww, and tells the animations and scenes which one is on:

   ```bash
   ~/.local/bin/sfondo                  # a random one
   ~/.local/bin/sfondo 2                # the Death Star
   ~/.local/bin/sfondo predefinito 3    # the moon, now and at every start ("caso" goes back to random)
   ```

   Run `~/.local/bin/sfondo avvio` when Hyprland starts to get your default, or a random one.

2. **Bind the key** in Hyprland, replacing your terminal shortcut. In `hyprland.lua`:

   ```lua
   hl.layer_rule({ name = "blackhole", match = { namespace = "blackhole" }, no_anim = true })
   hl.bind("SUPER + Q", hl.dsp.exec_cmd(os.getenv("HOME") .. "/.local/bin/blackhole-open || kitty"))
   ```

3. **Show the scenes** in every new kitty window. In `~/.bashrc`:

   ```bash
   [[ -f ~/.local/share/blackhole/start.sh ]] && source ~/.local/share/blackhole/start.sh
   ```

   This also makes plain `fastfetch` show a random scene, and `fastfetch 1` to `4` a specific one, and `fastfetch 2 3` the third scene of the second wallpaper. With any other option it is the normal fastfetch.

## Good to know

- The wallpapers are 2560×1600. On other sizes they are scaled to fill the screen, which I haven't tested.
- The animation starts from the wallpaper chosen with `sfondo`: if you set another picture yourself, it changes when the animation begins.
- When video memory is full, for example with a local AI model loaded, the CPU draws the animation at half resolution, less smoothly.
- Terminals narrower than 96 columns show a simple list instead of the full scene.
- If you shrink an open terminal a lot, its text can wrap over the drawing. `clear` fixes it.
- CPU and GPU load in the second scene come from the status bar in my own setup. Without it, those two lines are left out.
- The scenes, the `sfondo` command and the code comments are in Italian.

| Variable | Effect |
|---|---|
| `BH_ANIM=0…3` | Choose the opening animation |
| `BH_THEME=0…3` | Choose the wallpaper the animation belongs to |
| `BH_OUTPUT=name` | Choose the monitor |
| `BH_SLOW=4` | Slow the animation down, for recording |

## License

[MIT](LICENSE). Made with the help of Claude Code.

The Death Star is unofficial fan art. Star Wars belongs to Lucasfilm and Disney, who have nothing to do with this project.
