# blackhole-wall

**A black hole wallpaper that wakes up and builds your terminal.** Press `Super+Q`: the black hole on the desktop starts moving, collapses, explodes, and its dots land as the text of a new kitty window.

**English** · [Italiano](README.it.md)

![Two black holes merge, explode and become a terminal](docs/demo.gif)

For Hyprland, or another Wayland compositor with `wlr-layer-shell` (only Hyprland is tested).

## What's inside

- **The wallpaper**: drawn from scratch by [`blackhole.cpp`](blackhole.cpp). It traces light around a non-rotating black hole, adds the Doppler effect to the disc, then turns the result into about 60,000 dots.
- **Four opening animations**, picked at random and never the same twice in a row: the disc collapses, a second black hole arrives and merges, two jets fire, or you fall in.
- **Three terminal scenes** with your system info, replacing the usual fastfetch logo. They keep moving for about a minute, then stop.

![The three terminal scenes](docs/scenes.png)

The terminal opens at once underneath and the animation only covers it, so you never lose it. Press `Super+Q` again to skip the animation.

## Requirements

On Arch Linux:

```bash
sudo pacman -S --needed base-devel wayland wayland-protocols libglvnd freetype2 fontconfig \
  ffmpeg kitty fastfetch awww ttf-cascadia-code-nerd
```

## Install

```bash
git clone https://github.com/Doter-hub/blackhole-wall.git
cd blackhole-wall
./build.sh
```

It compiles and installs into your home, without sudo. Then:

1. **Set the wallpaper**, with awww or any other tool:

   ```bash
   awww img ~/Pictures/wallpapers/blackhole.png
   ```

2. **Bind the key** in Hyprland, replacing your terminal shortcut. In `hyprland.lua`:

   ```lua
   hl.layer_rule({ name = "blackhole", match = { namespace = "blackhole" }, no_anim = true })
   hl.bind("SUPER + Q", hl.dsp.exec_cmd(os.getenv("HOME") .. "/.local/bin/blackhole-open || kitty"))
   ```

3. **Show the scenes** in every new kitty window. In `~/.bashrc`:

   ```bash
   [[ -f ~/.local/share/blackhole/start.sh ]] && source ~/.local/share/blackhole/start.sh
   ```

   This also makes plain `fastfetch` show a random scene, and `fastfetch 0`, `1` or `2` a specific one. With any other option it is the normal fastfetch.

## Good to know

- The wallpaper is 2560×1600. On other sizes it is scaled to fill the screen, which I haven't tested.
- The animation starts from this wallpaper: with a different one, the picture changes when it begins.
- Terminals narrower than 96 columns show a simple list instead of the full scene.
- If you shrink an open terminal a lot, its text can wrap over the drawing. `clear` fixes it.
- CPU and GPU load in the second scene come from the status bar in my own setup. Without it, those two lines are left out.
- The scenes and the code comments are in Italian.

| Variable | Effect |
|---|---|
| `BH_ANIM=0…3` | Choose the opening animation |
| `BH_OUTPUT=name` | Choose the monitor |
| `BH_SLOW=4` | Slow the animation down, for recording |

## License

[MIT](LICENSE). Made with the help of Claude Code.
