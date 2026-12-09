# MyBar

![MyBar](screenshots/mybar.png)

MyBar is a custom status bar written in C using GTK4 and gtk4-layer-shell. I'm building it as a lightweight alternative to Waybar for my Arch Linux setup running Niri.

The goal is to have a bar that I can build and maintain myself, with each module handling its own functionality.

## Features

Currently implemented modules:

- **Workspaces** - Displays workspaces for each monitor using Niri's IPC event stream. Workspace buttons can be used to switch between workspaces.
- **Window title** - Displays the currently focused window's title.
- **System tray** - Displays tray icons through the StatusNotifier protocol.
- **Volume** - Displays audio volume information.
- **Memory** - Displays system memory usage.
- **Wi-Fi** - Displays network information.
- **Power** - Displays battery information.
- **Clock** - Displays the current date and time.

The bar is created separately for each connected monitor. Each bar is pinned to its respective output using gtk4-layer-shell.

## Project structure

```text
mybar/
├── include/
│   ├── bar.h
│   └── modules/
│       ├── clock.h
│       ├── memory.h
│       ├── power.h
│       ├── wifi.h
│       ├── volume.h
│       ├── workspace.h
│       └── tray.h
├── src/
│   ├── main.c
│   ├── bar.c
│   └── modules/
│       ├── clock.c
│       ├── memory.c
│       ├── power.c
│       ├── wifi.c
│       ├── volume.c
│       ├── workspace.c
│       └── tray.c
├── resources/
│   └── styles.css
├── screenshots/
│   └── mybar.png
├── compile_flags.txt
├── README.md
└── mybar
```

### How it works

The project is split into two main parts: the bar itself and its modules.

**`main.c`**

Handles application startup and initializes the GTK application.

**`bar.c`**

Creates the bar window and sets it up using GTK4 and gtk4-layer-shell. It handles the monitor assignment, layer, positioning, CSS loading, and placement of the different modules.

**`modules/`**

Each module has its own source and header file. This keeps the functionality separated instead of having everything handled inside `bar.c`.

**`resources/styles.css`**

Handles the appearance of the bar and its modules. Each module has its own CSS class so its styling can be adjusted independently.

### Workspace module

The workspace module uses Niri's IPC event stream through the socket provided by `$NIRI_SOCKET`.

It listens for workspace and window events and updates the displayed information when something changes. Each monitor has its own workspace module, which filters the workspace buttons based on its output.

## Requirements

The project currently depends on:

- Arch Linux
- GTK4
- gtk4-layer-shell
- JSON-GLib
- GCC
- pkg-config
- Niri

Install the required development packages on Arch Linux:

```bash
sudo pacman -S gtk4 gtk4-layer-shell json-glib gcc pkgconf
```

## Building

Compile the project from its root directory:

```bash
gcc -Iinclude src/main.c src/bar.c \
  src/modules/clock.c \
  src/modules/memory.c \
  src/modules/power.c \
  src/modules/wifi.c \
  src/modules/volume.c \
  src/modules/workspace.c \
  src/modules/tray.c \
  -o mybar \
  $(pkg-config --cflags --libs gtk4 gtk4-layer-shell-0 json-glib-1.0)
```

Run MyBar:

```bash
./mybar
```

Make sure to run it from the project root directory. The CSS file is loaded using a relative path:

```text
resources/styles.css
```

## Running MyBar with systemd

Instead of manually running `./mybar` every time I log into my desktop, I use a systemd user service to manage the process.

This lets systemd start MyBar automatically and restart it if it exits unsuccessfully.

### 1. Create the service directory

```bash
mkdir -p ~/.config/systemd/user
```

### 2. Create the service file

```bash
nvim ~/.config/systemd/user/mybar.service
```

Add the following:

```ini
[Unit]
Description=MyBar status bar
After=graphical-session.target

[Service]
Type=simple
WorkingDirectory=/home/<username>/dev/mybar
ExecStart=/home/<username>/dev/mybar/mybar
Restart=on-failure
RestartSec=2

[Install]
WantedBy=default.target
```

**A few things to keep in mind:**

- `WorkingDirectory` should point to the root of the MyBar project.
- `ExecStart` should point to the compiled executable.
- Replace `<username>` with your Linux username and adjust the project path if necessary.
- `Restart=on-failure` tells systemd to restart MyBar if it exits unsuccessfully.

### 3. Reload systemd

After saving the service file:

```bash
systemctl --user daemon-reload
```

### 4. Enable and start MyBar

```bash
systemctl --user enable --now mybar.service
```

This enables automatic startup and starts MyBar immediately.

### 5. Managing the service

Some useful commands:

| Command | Description |
|---|---|
| `systemctl --user start mybar` | Start MyBar |
| `systemctl --user stop mybar` | Stop MyBar |
| `systemctl --user restart mybar` | Restart MyBar |
| `systemctl --user status mybar` | Check service status |
| `systemctl --user disable mybar` | Disable automatic startup |
| `journalctl --user -u mybar` | View service logs |
| `journalctl --user -u mybar -f` | Follow logs in real time |

Once enabled, MyBar should start automatically with the user systemd session.

## Development

When making changes to the source files, recompile the project and restart the service to apply them:

```bash
systemctl --user stop mybar
```

Compile using the command above, then:

```bash
systemctl --user start mybar
```

Or simply restart it after compiling:

```bash
systemctl --user restart mybar
```

MyBar is still a work in progress. I'm building it module by module and keeping the implementation as simple as possible.
