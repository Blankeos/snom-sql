# Platforms

A system counts as working once the real app ran on it. Here is what ran where, in December 2026.

| | Mac, Apple silicon | Linux, arm64 | Linux, x86_64 | Windows |
| --- | --- | --- | --- | --- |
| Builds | yes | yes | yes | our Blood code compiles, the app does not link yet |
| Unit tests | 380 of 380 | 380 of 380 | 306 of 306, before 0.3.0 | not run |
| `scripts/e2e` | 61 of 61 | 61 of 61 | 37 of 37, before 0.3.0, some only one at a time ¹ | not run |
| A real window: drawing, clicks | yes | Wayland and X11 | X11 | no |
| Typing and running a query | yes | yes | yes | no |
| A diagram as a PNG | yes | yes | not tried | no |
| Clipboard, dark mode, 2× | yes | yes | not tried | no |
| SQLite | yes | yes | yes | no |
| PostgreSQL: TLS, refused certificates, SSH tunnel | yes | yes | not tried | no |
| Passwords | Keychain | Secret Service (gnome-keyring) | not tried | no |
| DuckDB, `pg_dump` and back | yes | yes | not tried | no |
| Size of the download | 5.5 MB | 7.8 MB | 8.1 MB | |

¹ An emulated Intel processor that also had to draw in software. Four at once ran out of time, alone they pass.

Linux ran in containers of Ubuntu 22.04 and Debian 13, with sway, GNOME's window manager and openbox, always **drawing in software**. Not tried: a real graphics card, a whole GNOME or KDE session, KWallet, other distributions.

## Linux

Needs glibc 2.34 (Ubuntu 22.04, Debian 12, Fedora 35 or newer), a Vulkan driver, and what desktops bring along: SQLite 3.37, OpenSSL 3, zlib, D-Bus, Fontconfig, FreeType.

```sh
tar xzf snom-sql-x86_64-linux.tar.gz
snom-sql-x86_64-linux/snom-sql          # just run it
snom-sql-x86_64-linux/install.sh        # or put it among your apps, without root
snom-sql-x86_64-linux/install.sh --remove
```

- Settings are in `~/.config/snom-sql`, or where `XDG_CONFIG_HOME` says.
- Passwords go to the Secret Service, which GNOME Keyring and KWallet provide. Without one the app says so, keeps them until it quits, and writes them nowhere.
- File dialogs, dark mode and links go through the desktop's portal.
- DuckDB files need `libduckdb.so` from [duckdb.org](https://duckdb.org/install) in `~/.local/share/snom-sql`.

What the Mac has and Linux does not, because Blood's `ui` does not have it there yet: files dropped on the window, spreading two fingers to zoom, scrolling sideways with a wheel, screen readers, and input methods under Wayland. On Wayland the app goes through XWayland where the desktop draws no frame by itself, as GNOME does. One extra font covers what the main one lacks, so Chinese, Japanese and Korean show when a font for them is installed, and colour emoji may not.

### Building

```sh
sudo scripts/setup-ubuntu.sh   # Ubuntu 22.04 or newer: Clang 19, wgpu-native and the headers
blood pkg fetch
blood build --release -o build/snom-sql
scripts/package-linux.sh       # dist/snom-sql-x86_64-linux.tar.gz
```

The package runs on systems as old as the one it is built on. The Linux workflow uses Ubuntu 22.04.

## Windows

Blood 0.0.25 can build windowed programs for Windows on x86_64, marked experimental. All of the app's Blood code compiles for it, checked from a Mac with `blood build --target x86_64-pc-windows-msvc --emit ir`. Nothing has run on Windows. Missing:

- A `windows/` folder beside `linux/`, behind the same functions: menu and dialogs, Credential Manager, TLS through Schannel, starting `ssh` and other tools, opening links.
- `unix/` without POSIX threads, `fork` and `dlopen`, and SQLite and zlib to link with.
- A Windows computer to build and try it on, with Clang and Microsoft's Build Tools. It cannot be linked from here.
