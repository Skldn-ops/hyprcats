# Installing on Arch Linux

```sh
sudo pacman -S --needed base-devel wayland json-c libpng util-linux
make install
~/.local/bin/hyprcats on
```

## Select pets

Open `~/.config/hyprcats/config.ini` or `$XDG_CONFIG_HOME/hyprcats/config.ini`, if XDG_CONFIG_HOME is set

Example with dragons:

```ini
[character0]
name = black-dragon
scale = 3

[character1]
name = white-dragon
scale = 3
```

Save and restart:

```sh
~/.local/bin/hyprcats off
~/.local/bin/hyprcats on
```

| Pet | Frame size | Frames |
|---|---|---|
| orange-cat | 56 × 56 | 230 |
| gray-cat | 56 × 56 | 230 |
| black-dragon | 88 × 88 | 317 |
| white-dragon | 88 × 88 | 317 |

Sprite sheets use `density = 1`. Each large pixel in the artwork occupies 2 × 2 pixels in the PNG file. At the default `scale = 3`, it occupies 6 × 6 logical screen pixels.

For cats, a scale of up to 6 is permissible; for dragons, up to 4

## Controls

- `~/.local/bin/hyprcats on` launches one pair. It is safe to run this command multiple times.
- `~/.local/bin/hyprcats off` stops the process and waits for the lock to be released.
- A single left-click on a dragon immediately displays a heart. If the dragon is standing or walking, it will instantly jump up, spread its arms, and wag its tail.
- To pick up a dragon, double-click the left mouse button in the same spot within 350 ms, and keep the button held down after the second click. While the dragon is jumping, you can click again at the original location.
- You can pick up the cat by clicking the left mouse button
- Move the mouse and release the button while in motion to throw the cat. If you pause before releasing, it will drop straight down.
- Hearts appear when you pick up or put down your pet, pet it, or play with it.
- Use the right mouse button to put your pet to sleep or wake it up. Scrolling the mouse wheel rolls it onto its back. Clicking the mouse wheel has no effect.
- Place awake pets next to each other; they will jump up together. There is a pause of up to 12 seconds between play sessions.
- If left unattended, pets will wander around and fall asleep after about a minute. Dragons may occasionally take flight while wandering.

## How to draw your own pet

Copy one of the directories into `~/.local/share/hyprcats/characters/` under a new name. Edit the PNG and `character.ini` files within this copy, specify the new name in your user `config.ini`, and restart the application.

Each PNG file consists of a single horizontal strip of equally sized frames with a transparent background and no gaps. Draw the character facing to the right; frames are automatically mirrored when the character moves to the left. Leave space at the top for a heart icon. The width of the PNG strip is calculated as `width × density × frames`, and the height as `height × density`. Below is an example of a minimal `character.ini` for an `idle.png` strip (256 × 64) and a `fly.png` strip (768 × 64).

```ini
[character]
width = 64
height = 64

[anchor]
x = 32
y = 63

[idle]
file = idle.png
frames = 4
fps = 6
loop = true

[fly]
file = fly.png
frames = 12
fps = 16
loop = true
```

- `width` and `height` define the logical dimensions of a single frame, ranging from 8 to 96.
- `density` (within the `character` section) specifies the number of source pixels per logical unit along each axis. The default value is 1 for standard pixel-art sets. For anti-aliased (smoothed) graphics, set this to 2 and create your PNG files at double the size. For example, in a custom set with `width = 64`, `height = 64`, and `density = 2`, a single PNG frame would be 128 × 128 pixels. The maximum dimension for any side of a PNG frame is 128 pixels. The frame size remains consistent across all actions.
- `x` defines the horizontal anchor point for elements like hearts or proximity indicators during gameplay, while `y` defines the floor line relative to the top edge of the frame. If no anchor is specified, the horizontal center and the bottom edge are used by default.
- For each movement section, specify `file`, `frames` (1–128), `fps` (1–30), and `loop` (`true` or `false`). If looping is disabled, the final frame of the animation will remain displayed until the action changes.
- If `loop_from` is specified while `loop = true`, the initial frames will play only once. Frame numbering starts at zero. This is how dragons spread their wings once during a descent.
- For a smooth descent, define the grip coordinates (`grip_x`, `grip_y`) and the floor-line offset (`air_offset`) measured in logical pixels within the `[anchor]` section. You will also need to provide `held` (with a non-zero `loop_from`), `fall`, and `flare` (the preparation for landing). If `air_offset` is omitted, the standard falling animation is used instead.
- The optional `[hop]` section defines the dragon's reaction to a click. If it is not provided, the `happy` animation is used the same one triggered when the dragon is petted.
- An "idle" state is mandatory. Other available sections include: walk, run, held, fall, sleep, play, happy, landing, flip, and fly. If "run" is missing, "walk" is used instead; for any other missing states, "idle" is used. Including a "fly" section enables flight behavior during entry, exit, and certain walking sequences.
- Place comments—marked with a `#` or a semicolon on their own separate lines. Specify filenames without quotation marks or file paths.
## Resources

If the pets are not visible, check `hyprctl -j workspaces` and open the first available workspace number. The terminal itself also occupies a workspace. The launch log can be found at `$XDG_RUNTIME_DIR/hyprcats/log`.

## Delete

```sh
~/.local/bin/hyprcats off
rm -f ~/.local/bin/hyprcats ~/.local/lib/hyprcats/hyprcats
rmdir ~/.local/lib/hyprcats
# Deletes config files:
rm -f "${XDG_CONFIG_HOME:-$HOME/.config}/hyprcats/config.ini"
rmdir "${XDG_CONFIG_HOME:-$HOME/.config}/hyprcats"
# Deletes sprites:
rm -rf "${XDG_DATA_HOME:-$HOME/.local/share}/hyprcats"
```
