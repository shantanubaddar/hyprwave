# hyprwave - v2.0

A sleek, modern music control bar for Wayland compositors (Hyprland, Niri, Sway, MangoWM, etc.) with MPRIS integration, 15 built-in themes, Liquid Glass, custom button icons, automatic + manual scaling, and live customization.

hyprwave is officially complete!

**NEW in v2.0:** Auto & 1x–4x Scaling, Liquid Glass (tunable opacity), Custom Button Icons, Multi-Monitor Support, Tokyo Night Theme, Visualizer Sensitivity, Inline Artwork Support, and a complete stability/performance overhaul.

Built and primarily tested on Niri, for all Wayland compositors that support GTK4 and GTK4-layer-shell.

Check out the subreddit for posting your rices, themes, favorite albums -> https://www.reddit.com/r/hyprwave/

# Your Control Bar, Your Imagination

<img width="1296" height="425" alt="image" src="https://github.com/user-attachments/assets/a1e84545-287d-4209-8aa0-ca9c9d48c237" />

<img width="1296" height="425" alt="image" src="https://github.com/user-attachments/assets/3fd57515-4a55-4cbd-bba2-9850db5502e1" />


<img width="289" height="301" alt="image" src="https://github.com/user-attachments/assets/53a82a39-b073-4b05-8aaf-bdc3698a0fe9" />

<img width="240" height="314" alt="image" src="https://github.com/user-attachments/assets/7085b6b7-35d6-4cb7-8256-875929546b42" />

Style hyprwave to your taste with 15 built-in themes, or create your own!

## Built-in Themes

hyprwave v2.0 includes 15 stunning themes:

- **mystic-portal** - Purple/pink portal with blue depths (default)
- **nebula** - Deep space with orange stars and teal nebulae
- **octane** - Pure black and white minimalist (shown below)
- **noir-esque** - Dark backdrop with cream and gold accents
- **emerald-splash** - Dark forest with bright emerald and mint
- **pink-europa** - Dark silhouettes with pink and peach sunset
- **glacier** - Icy white with glacier blue accents
- **midnight-city** - Dark cityscape with bright blue accents
- **prismarine-wave** - Turquoise ocean waves
- **pink-punk** - Soft pink clouds with hot pink accents
- **love-sick** - Rainy night with hot pink and orange neon
- **lucid-dreaming** - Dark base with vibrant pink/purple/cyan retro
- **neo-lights** - Dark base with multi-color neon accents
- **deathstar** - Dark smoky with silver/cyan racing aesthetic
- **tokyo-night** - Deep twilight indigo with electric blue and violet accents (NEW in v2.0)

Switch instantly (live hot-reload, no restart!) with `hyprwave-toggle set-theme <name>`!

## OCTANE THEME 

<img width="1366" height="768" alt="2026-01-30 00-05-13" src="https://github.com/user-attachments/assets/777942b8-5be2-46bf-be2b-209f4c8eb7e7" />
<img width="1366" height="768" alt="2026-01-30 00-04-10" src="https://github.com/user-attachments/assets/4c230ca6-4b08-42fd-8a86-eb42f16ef1aa" />
<img width="1366" height="768" alt="2026-01-30 00-04-29" src="https://github.com/user-attachments/assets/8c0d18a9-ee99-4455-9cd3-0c13f5082303" />
<img width="1366" height="768" alt="2026-01-30 00-04-46" src="https://github.com/user-attachments/assets/e5cce51b-8bdd-4e69-b5f6-5a71456dc459" />

<img width="629" height="351" alt="2026-01-29 18-10-19" src="https://github.com/user-attachments/assets/88fab7b1-160e-496d-9836-27cc5db8dbd5" />

Check out THEMES.md to see theme palettes and previews!

## Screenshots & GIFs

### Vertical Layout

<img width="105" height="305" alt="image" src="https://github.com/user-attachments/assets/7675da1e-d6ae-417d-8201-17e1eb670ed0" />

<img width="313" height="377" alt="image" src="https://github.com/user-attachments/assets/432a85ad-a013-400c-9652-2481ff9a93ad" />

### Horizontal Layout

<img width="388" height="84" alt="image" src="https://github.com/user-attachments/assets/67a477a9-3cdc-4029-941c-d99cff080b16" />

<img width="449" height="275" alt="image" src="https://github.com/user-attachments/assets/0b1bede5-102b-484b-ab23-d7a6f87fe8ac" />

### Audio Visualizer (Idle Mode - Horizontal)

#### Top Bar
<img width="361" height="296" alt="2026-01-25 17-19-32" src="https://github.com/user-attachments/assets/02424fab-6da7-40a3-bf45-a69595a299fb" />

#### Bottom Bar
<img width="633" height="746" alt="2026-01-25 17-09-42" src="https://github.com/user-attachments/assets/3e4228f3-6cda-4fd8-bbd6-426ab24df9cf" />

#### Transition from control bar to visualizer bar
![ezgif-10ec52723eb401f8](https://github.com/user-attachments/assets/f974ff9b-6271-4dcd-833c-230bb1dbf951)

### Dot Matrix Display (Idle Mode - Vertical)

https://github.com/user-attachments/assets/c4e84d3c-c93f-4bfe-b5e9-f7888b3b8b53

<img width="1366" height="768" alt="2026-02-01 22-40-45" src="https://github.com/user-attachments/assets/b7bd1bc0-f56f-437c-b938-adc9210e3c83" />

### Layout Examples

#### Right

![right](https://github.com/user-attachments/assets/0ecf38e1-535c-4858-91d8-190e9c9fd55a)

#### Top

![top](https://github.com/user-attachments/assets/eb1e279f-e47d-4f37-82ef-833810014fc9)

#### Bottom

![bottom](https://github.com/user-attachments/assets/9dab5619-efc3-4523-a135-038c3c6b2551)

#### Left

![left](https://github.com/user-attachments/assets/e02741cc-738d-4e3e-a097-89b98934842d)

## Features

- **15 Built-in Themes** - From minimalist to vibrant (including `tokyo-night`), switch themes live with zero restart
- **Liquid Glass Mode (NEW in v2.0)** - Translucent frosted glass styling with specular highlights and tunable opacity (`0.15`–`0.95`), pairs with compositor backdrop blur
- **Custom Control Button Icons (NEW in v2.0)** - Swap `play`, `pause`, `next`, and `previous` icons with your own PNG/SVG/JPG/WebP images right in `config.conf`
- **Auto & Custom Scaling (NEW in v2.0)** - Automatically adapts to your monitor resolution (`auto_scale = true`) plus live `1x`–`4x` expanded card ratios (`card_scale`)
- **Multi-Monitor Support (NEW in v2.0)** - Pin HyprWave & notifications to a specific output (`monitor = DP-1`), and notifications never escape onto adjacent screens
- **Dynamic Position Switching** - Move HyprWave to any edge on-the-fly
- **Custom Theme Support** - Create and share your own themes easily
- **MPRIS Integration** - Works with Spotify, VLC, Orchard, web browsers, and any MPRIS2 player (including inline `data:` base64 and local artwork)
- **Live Progress & Volume Controls** - Theme-matched GTK4 sliders with double-click or keybind (`hyprwave-toggle volume`) toggle
- **Audio Visualizer** - Real-time PipeWire/PulseAudio visualization with configurable sensitivity (`sensitivity = 1.0`) and automatic corking when idle
- **Dot Matrix Display** - Theme-colored 8-bit scrolling text for vertical layouts (with optional `show_text = false` timer-only mode)
- **Now Playing Notifications** - Clean `GtkRevealer` slide-in notifications for track changes
- **Layer & Exclusive Zone Control** - Choose which layer (`background`, `bottom`, `top`, `overlay`) to render on and overlap behavior
- **Gaming Support** - Control music during gameplay without touching the mouse
- **Optimized Resource Usage** - ~15–20MB private RAM (~60–75MB RSS), <0.1% idle CPU, plus opt-in `low_memory = true` Cairo mode
- **Dynamic Island Inspired Animation** - Smooth morphing transitions between modes

### Theme System (Live Reload in v2.0)

Switch between 15 pre-made themes instantaneously via `SIGHUP` (no process restart!):

```bash
hyprwave-toggle set-theme tokyo-night  # Deep twilight indigo & electric blue
hyprwave-toggle set-theme nebula       # Deep space theme
hyprwave-toggle set-theme octane       # Minimalist black/white
hyprwave-toggle set-theme glacier      # Icy blue and white
hyprwave-toggle set-theme love-sick    # Hot pink neon
```

**Theme Features:**
- Instant live CSS hot-reload (no audio/D-Bus disconnect)
- 15 carefully designed color palettes
- Theme-matched vertical dot-matrix font & symbolic volume icons (works on both dark and light themes)
- User themes take priority over system themes

**Example:-**

https://github.com/user-attachments/assets/c3f54fad-f519-4b22-b707-e4f87544620e

### Liquid Glass (NEW in v2.0)

<img width="810" height="425" alt="image" src="https://github.com/user-attachments/assets/e0d6ff78-5580-431a-bbab-63200f0ff00c" />

Toggle Liquid Glass and tune the frost opacity (`0.15` to `0.95`) live:
```bash
hyprwave-toggle set-glass on
hyprwave-toggle set-glass off
hyprwave-toggle set-glass 0.55   # Any value between 0.15 and 0.95
```

For true frosted backdrop blur behind the glass pill, enable layer blur in your compositor (e.g. Hyprland):
```conf
layerrule = blur, hyprwave
layerrule = ignorealpha 0.2, hyprwave
layerrule = blur, hyprwave-notification
layerrule = ignorealpha 0.2, hyprwave-notification
```

### Scaling (NEW in v2.0)

HyprWave automatically adapts to your monitor's resolution (`auto_scale = true`, relative to a 768p baseline). You can also scale the expanded album card & volume bar live (`1x`–`4x` or `auto`):
```bash
hyprwave-toggle set-scale auto
hyprwave-toggle set-scale 1
hyprwave-toggle set-scale 2
hyprwave-toggle set-scale 3
hyprwave-toggle set-scale 4
```

<img width="1400" height="1237" alt="image" src="https://github.com/user-attachments/assets/f89918be-899d-43a6-be02-c32aef993e14" />

### Custom Control Button Icons (NEW in v2.0)

Replace the built-in `play`, `pause`, `next`, and `previous` icons with your own PNG, SVG, JPG, or WebP images in `~/.config/hyprwave/config.conf` (supports `~/` paths):

```conf
[Icons]
play = ~/Pictures/icons/play.png
pause = ~/Pictures/icons/pause.png
next = ~/Pictures/icons/next.png
previous = ~/Pictures/icons/prev.png
size = 24
```

Reload icons live without restarting: `pkill -HUP -x hyprwave`. Leave any entry empty to fall back to the built-in icon.

### Dynamic Position Switching

Move HyprWave to any edge without editing config files:

```bash
hyprwave-toggle set-position left     # Move to left edge
hyprwave-toggle set-position right    # Move to right edge
hyprwave-toggle set-position top      # Move to top edge
hyprwave-toggle set-position bottom   # Move to bottom edge
```

**Example:-**

https://github.com/user-attachments/assets/25fbc88e-5ea7-4d47-835d-341270dfba24

### Audio Visualizer

The visualizer captures your system audio playback and displays real-time frequency bars. After a configurable period of inactivity, HyprWave morphs into an animated visualizer and automatically corks the PulseAudio stream when you leave idle mode or hide the bar.

Features:
- Real-time audio frequency visualization (PipeWire/Hi-Fi sink safe)
- Configurable sensitivity (`[Visualizer] sensitivity = 1.0`, range `0.1`–`20.0`) for quiet or loud listening
- Smooth Dynamic Island-style morph animations
- Configurable idle timeout (`0` to disable)
- Works in horizontal layouts (top/bottom edges)

### Dot Matrix Display

Vertical mode features a retro 8-bit dot-matrix idle display with:
- Theme-colored scrolling song and artist names (toggleable via `[VerticalDisplay] show_text = true|false`)
- Animated PAUSE and PLAY indicators
- Mouse hover restores the control bar
- Customizable font (replace VT323 with your own)

### Media Control Keybinds

Control your music without touching the mouse — even during fullscreen gameplay or when HyprWave is hidden!

### Now Playing Notifications

Smooth `GtkRevealer` slide-in notifications appear in the top-right corner of your chosen monitor when tracks change, showing album art, song title, and artist (safe on multi-monitor setups).

https://github.com/user-attachments/assets/7328c91b-c9fa-43ac-a8fd-8c63c9b676d3

### Volume Control

Double-click the album cover — or run `hyprwave-toggle volume` — to reveal the flush volume slider. Auto-hides after 3 seconds of inactivity.

## Installation

### Dependencies

```bash
# Arch Linux / Manjaro
sudo pacman -S gtk4 gtk4-layer-shell pulseaudio glib-networking

# Ubuntu / Debian
sudo apt install libgtk-4-dev gtk4-layer-shell libpulse-dev glib-networking

# Fedora
sudo dnf install gtk4-devel gtk4-layer-shell-devel pulseaudio-libs-devel glib-networking
```

### Arch(-based)

> **Note:** While the AUR is locked down, please install **v2.0** by [building from source](#building-from-source) below (`make && make install`) so you get the latest release.

```bash
yay -S hyprwave
```

### NixOS

Installing the package:
1. Download the `default.nix` File.
2. Add the package to your `configuration.nix` or `flake.nix`:
```nix
let
  hyprwave = pkgs.callPackage ./path/to/default.nix { };
in
...
environment.systemPackages = with pkgs; [
  hyprwave
];
```
3. Rebuild.

Testing the package without installing:
```bash
nix run github:shantanubaddar/hyprwave
```

### Building from Source

```bash
# Clone the repository
git clone https://github.com/shantanubaddar/hyprwave.git
cd hyprwave

# Build and install
make
make install
```

The installer will:
- Copy binary to `~/.local/bin/hyprwave`
- Install resources and icons to `~/.local/share/hyprwave/`
- Install all 15 themes to `~/.local/share/hyprwave/themes/`
- Install `hyprwave-toggle` script for keybinds
- Create default config at `~/.config/hyprwave/config.conf` on first run

## Usage

### Quick Start

1. **Install and run HyprWave**: `hyprwave`
2. **Start a music player** (Spotify, VLC, Orchard, Firefox, etc.)
3. **Control your music** with on-screen controls or keybinds
4. **Try different themes**: `hyprwave-toggle set-theme tokyo-night`
5. **Try Liquid Glass & scaling**: `hyprwave-toggle set-glass 0.55` / `hyprwave-toggle set-scale 2`
6. **Change position**: `hyprwave-toggle set-position bottom`

### Supported Music Players

**Fully Supported:**
- Spotify (Desktop app)
- VLC Media Player
- Orchard, Rhythmbox, Audacious, Strawberry, MPD (with mpDris2), and any MPRIS2-compatible player
- Web browsers (Firefox, Zen, Chromium) — including inline base64 `data:` artwork

## Configuration

### Config File

Edit `~/.config/hyprwave/config.conf`:

```conf
# HyprWave Configuration File

[General]
# Edge to anchor HyprWave to: right, left, top, bottom
edge = right

# Margin from the screen edge (in pixels, 0 allowed)
margin = 10

# Layer to render on: background, bottom, top, overlay
layer = overlay

# Exclusive zone: 0 = respect other bars (waybar), -1 = overlap everything
exclusive_zone = 0

# Auto-scale entire UI to monitor resolution (768p baseline)
auto_scale = true

# Expanded card size ratio: auto, 1, 2, 3, or 4
card_scale = auto

# Optional: pin HyprWave & notifications to a specific monitor (e.g. DP-1, eDP-1)
monitor =

# macOS Liquid Glass translucent/specular styling (pairs with compositor blur)
liquid_glass = false

# Liquid Glass frost opacity (0.15 = very sheer, 0.55 = balanced, 0.85 = dense frost)
glass_opacity = 0.55

# Opt-in software Cairo renderer to save ~12MB RAM on low-memory systems
low_memory = false

[Notifications]
enabled = true
now_playing = true

[Visualizer]
# Enable/disable visualizer (horizontal layout only)
enabled = true

# Idle timeout in seconds before visualizer appears (0 to disable)
idle_timeout = 5

# Sensitivity multiplier for visualizer bars (default: 1.0, range: 0.1 - 20.0)
sensitivity = 1.0

[VerticalDisplay]
enabled = true
idle_timeout = 5

# Show scrolling song/artist text in vertical idle mode (false = timer/status only)
show_text = true

[Icons]
# Optional custom control button icons (PNG, SVG, JPG, WebP; supports ~/ paths)
play =
pause =
next =
previous =
size = 20

[MusicPlayer]
preference = spotify,vlc,firefox,brave
```

**Note:** Position, themes, card scale, Liquid Glass, and custom icons can all be reloaded live!

**Note:** `layer` and `exclusive_zone` use `wlr-layer-shell` and work on **any compatible Wayland compositor** (Hyprland, Niri, Sway, MangoWM, river, wayfire, etc.).

## Customization

### Switching Themes

Change themes live (no restart):

```bash
# Try any of the 15 built-in themes
hyprwave-toggle set-theme tokyo-night
hyprwave-toggle set-theme nebula
hyprwave-toggle set-theme octane
hyprwave-toggle set-theme midnight-city
hyprwave-toggle set-theme glacier

# List all available themes
hyprwave-toggle set-theme
```

### Creating Custom Themes

1. **Create themes directory (system install users):**
   ```bash
   mkdir -p ~/.local/share/hyprwave/themes
   ```

2. **Copy a template:**
   ```bash
   cp ~/.local/share/hyprwave/themes/mystic-portal.css ~/.local/share/hyprwave/themes/my-theme.css
   ```

3. **Edit the CSS variables:**
   ```bash
   nano ~/.local/share/hyprwave/themes/my-theme.css
   ```

4. **Apply your theme live:**
   ```bash
   hyprwave-toggle set-theme my-theme
   ```

## Keybinds

### Hyprland

Add to `~/.config/hypr/hyprland.conf`:

```conf
# HyprWave - Window Controls
bind = SUPER_SHIFT, M, exec, hyprwave-toggle visibility
bind = SUPER, M, exec, hyprwave-toggle expand
bind = SUPER, V, exec, hyprwave-toggle volume

# HyprWave - Media Controls
bind = SUPER, P, exec, hyprwave-toggle play
bind = SUPER, PERIOD, exec, hyprwave-toggle next
bind = SUPER, COMMA, exec, hyprwave-toggle prev

# HyprWave - Live Customization (v2.0)
bind = SUPER_SHIFT, T, exec, hyprwave-toggle set-theme tokyo-night
bind = SUPER_SHIFT, G, exec, hyprwave-toggle set-glass on
bind = SUPER_SHIFT, LEFT, exec, hyprwave-toggle set-position left
bind = SUPER_SHIFT, RIGHT, exec, hyprwave-toggle set-position right
bind = SUPER_SHIFT, UP, exec, hyprwave-toggle set-position top
bind = SUPER_SHIFT, DOWN, exec, hyprwave-toggle set-position bottom
```

Reload: `hyprctl reload`

### Niri

Add to `~/.config/niri/config.kdl`:

```kdl
binds {
    // Window Controls
    MOD+SHIFT+M { spawn-sh "hyprwave-toggle visibility"; }
    MOD+M { spawn-sh "hyprwave-toggle expand"; }
    MOD+V { spawn-sh "hyprwave-toggle volume"; }
    
    // Media Controls
    MOD+P { spawn-sh "hyprwave-toggle play"; }
    MOD+PERIOD { spawn-sh "hyprwave-toggle next"; }
    MOD+COMMA { spawn-sh "hyprwave-toggle prev"; }
    
    // Live Customization (v2.0)
    MOD+SHIFT+T { spawn-sh "hyprwave-toggle set-theme tokyo-night"; }
    MOD+SHIFT+LEFT { spawn-sh "hyprwave-toggle set-position left"; }
    MOD+SHIFT+RIGHT { spawn-sh "hyprwave-toggle set-position right"; }
    MOD+SHIFT+UP { spawn-sh "hyprwave-toggle set-position top"; }
    MOD+SHIFT+DOWN { spawn-sh "hyprwave-toggle set-position bottom"; }
}
```

Reload: `niri msg action reload-config`

### Sway

Add to `~/.config/sway/config`:

```conf
# Window Controls
bindsym $mod+Shift+M exec hyprwave-toggle visibility
bindsym $mod+M exec hyprwave-toggle expand
bindsym $mod+V exec hyprwave-toggle volume

# Media Controls
bindsym $mod+P exec hyprwave-toggle play
bindsym $mod+period exec hyprwave-toggle next
bindsym $mod+comma exec hyprwave-toggle prev

# Live Customization (v2.0)
bindsym $mod+Shift+T exec hyprwave-toggle set-theme tokyo-night
bindsym $mod+Shift+Left exec hyprwave-toggle set-position left
bindsym $mod+Shift+Right exec hyprwave-toggle set-position right
bindsym $mod+Shift+Up exec hyprwave-toggle set-position top
bindsym $mod+Shift+Down exec hyprwave-toggle set-position bottom
```

Reload: `swaymsg reload`

### Keybind Demo

https://github.com/user-attachments/assets/5bd27ec4-6b51-46fb-bf6e-fcb3cb3252b1

### Auto-start

**Hyprland:**
```conf
exec-once = hyprwave
```

**Niri:**
```kdl
spawn-at-startup "hyprwave"
```

## Gaming Support

Control your music during gameplay without touching the mouse!

- ✅ Works during active gameplay
- ✅ No mouse needed
- ✅ Works when hidden
- ✅ Instant response

**Tested Games:** Terraria, Cuphead, Fallout New Vegas

<img width="1366" height="768" alt="2026-02-15 13-24-28" src="https://github.com/user-attachments/assets/935e4124-3b14-4a39-afb6-bae5a1251de6" />

## Troubleshooting

### Black box around HyprWave (Hyprland)

If you see a dark box around HyprWave when **not** using Liquid Glass:
```conf
layerrule = noblur, hyprwave
layerrule = noblur, hyprwave-notification
```

### Theme/Position/Scale changes not working

1. Ensure HyprWave is running
2. Test manually: `hyprwave-toggle set-theme tokyo-night`
3. Make sure you're running the v2.0 binary (`which hyprwave`)

### Other Issues

See [GitHub Issues](https://github.com/shantanubaddar/hyprwave/issues) for common problems and solutions.

## Technical Details

- **Language:** C (`-O2 -Wall -Wextra`)
- **GUI:** GTK4
- **Layer Shell:** gtk4-layer-shell
- **Audio:** PulseAudio / PipeWire
- **IPC:** D-Bus (MPRIS2)
- **Memory:** ~15–20MB private RAM (~60–75MB RSS; opt-in `low_memory = true` Cairo mode drops ~12MB further)
- **CPU:** <0.1% idle (visualizer corked when not active), <2% with active visualizer

### File Paths

**Local Install (`make install`):**
- Binary: `~/.local/bin/hyprwave` & `~/.local/bin/hyprwave-toggle`
- Resources: `~/.local/share/hyprwave/`
- Themes: `~/.local/share/hyprwave/themes/`

**System Install:**
- Binary: `/usr/bin/hyprwave`
- System resources: `/usr/share/hyprwave/`
- System themes: `/usr/share/hyprwave/themes/`
- User overrides: `~/.local/share/hyprwave/themes/` & `~/.local/share/hyprwave/style.css`

**Config:** `~/.config/hyprwave/config.conf`

## Changelog

### v2.0 (Latest)
- **NEW:** Automatic screen-size UI scaling (`auto_scale = true`) + live `1x`–`4x` expanded card ratios (`card_scale` / `hyprwave-toggle set-scale`)
- **NEW:** macOS Liquid Glass mode (`liquid_glass = true`, tunable `glass_opacity = 0.15..0.95`, `hyprwave-toggle set-glass`) compatible with all 15 themes
- **NEW:** Custom control button icons (`[Icons]` `play`, `pause`, `next`, `previous`, `size`) supporting PNG/SVG/JPG/WebP and `~/` paths with live `SIGHUP` reload
- **NEW:** Built-in `tokyo-night` theme (15 themes total) and `hyprwave-toggle volume` keybind
- **NEW:** Multi-monitor pinning (`monitor =`) and `GtkRevealer`-based notifications that never escape onto a second monitor (#23)
- **NEW:** Visualizer sensitivity multiplier (`[Visualizer] sensitivity = 1.0`, #22) and PipeWire/Hi-Fi-safe audio capture (#18)
- **NEW:** Inline `data:image/...;base64,...` and bare-path album art support (fixes Orchard & web players, #25)
- **NEW:** `[VerticalDisplay] show_text = true|false` option (#18) and opt-in `low_memory = true` Cairo mode + `malloc_trim(0)`
- **FIX:** Async-signal-safe `SIGUSR1`/`SIGUSR2`/`SIGHUP`/`SIGRTMIN..+3` handlers (fixes media keybinds killing HyprWave, #19)
- **FIX:** Live `SIGHUP` theme/scale/glass/icon hot-reload, fixed `GError` double-free crash on partial configs, PulseAudio teardown race, dangling volume proxy, cohesive GTK4 sliders + symbolic volume icons, theme-colored vertical dot-matrix text, async HTTP album art, PA corking + gated visualizer loop, and `DESTDIR`-safe `Makefile`

### v1.0
- **NEW:** Theme system with 14 pre-made themes
- **NEW:** Dynamic position switching
- **NEW:** Custom theme support
- **NEW:** `set-theme` and `set-position` commands
- Improved path handling for AUR/local installs

## Contributing

Contributions welcome!
- [GitHub Issues](https://github.com/shantanubaddar/hyprwave/issues) - Report bugs
- [GitHub Discussions](https://github.com/shantanubaddar/hyprwave/discussions) - Feature requests
- [r/hyprwave](https://www.reddit.com/r/hyprwave/) - Share themes and rices

## License

Open source. Free to use, modify, and distribute.

## Acknowledgments

- Built with [GTK4](https://gtk.org/)
- Uses [gtk4-layer-shell](https://github.com/wmww/gtk-layer-shell)
- Audio via [PulseAudio](https://www.freedesktop.org/wiki/Software/PulseAudio/)
- Inspired by [waybar](https://github.com/Alexays/Waybar)

## Support

- **Issues:** [GitHub Issues](https://github.com/shantanubaddar/hyprwave/issues)
- **Discussions:** [GitHub Discussions](https://github.com/shantanubaddar/hyprwave/discussions)
- **Subreddit:** [r/hyprwave](https://www.reddit.com/r/hyprwave/)

## Stargazers

[![Star History Chart](https://api.star-history.com/svg?repos=shantanubaddar/hyprwave&type=Timeline)](https://star-history.com/#shantanubaddar/hyprwave&Timeline)
