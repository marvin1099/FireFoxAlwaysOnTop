# Firefox Always on Top

This repository provides a C++ on-device native messaging helper for the [Firefox Always on Top extension](https://addons.mozilla.org/en-US/firefox/addon/always-on-top/). It aims for the broadest practical cross-platform support and toggles the window under the pointer where the operating system and window manager allow it.

The primary repository is [Codeberg](https://codeberg.org/marvin1099/FireFoxAlwaysOnTop); [GitHub](https://github.com/marvin1099/FireFoxAlwaysOnTop) is a mirror.

## Platform support

| Platform/session | Support |
| --- | --- |
| Windows | Supported |
| Linux X11 | Supported with an EWMH-compatible window manager |
| KDE Plasma Wayland | Supported with the optional KWin backend (Qt 6 Core/DBus) |
| GNOME/Mutter and wlroots Wayland | Not supported; there is no shared API to control another app's window |
| macOS | Not supported |

`wlr-layer-shell` only raises a surface owned by its client; it cannot promote Firefox. Sandboxed Firefox builds may also need access to the host and session D-Bus.

## Build and install

### Linux (Debian/Ubuntu)

```sh
sudo apt install build-essential cmake libx11-dev
# Optional, for KDE Plasma Wayland:
sudo apt install qt6-base-dev

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix "$HOME/.local"
"$HOME/.local/bin/always_on_top" --install
```

By default, the installer writes the manifest to both Firefox locations:
`$XDG_CONFIG_HOME/mozilla/native-messaging-hosts` (or
`~/.config/mozilla/native-messaging-hosts` when `XDG_CONFIG_HOME` is unset) and
the legacy `~/.mozilla/native-messaging-hosts` directory. `--install` leaves
the executable where it is and registers that path. If you are installing a
downloaded binary, add `--with-binary` to copy it to
`~/.local/bin/always_on_top` before registering it:

```sh
./always_on_top-linux-x86_64 --install --with-binary
```

Use `--binary-dir DIRECTORY` instead to copy it into a different directory.
Keep the installed executable at its registered path.

#### LibreWolf on Linux

LibreWolf commonly uses `~/.librewolf/native-messaging-hosts` for user-level
native messaging manifests. Install the manifest there explicitly:

```sh
"./always_on_top-linux-x86_64" --install --with-binary \
  --manifest-dir "$HOME/.librewolf/native-messaging-hosts"
```

`--manifest-dir` writes `always_on_top.json` to the chosen directory instead of
the Firefox defaults. The binary is copied to `~/.local/bin/always_on_top`.
If your LibreWolf package uses a different manifest location, substitute that
directory.

### Windows

Build with CMake and Visual Studio, then run the executable with `--install`:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
.\build\Release\always_on_top.exe --install --with-binary
```

`--with-binary` copies the executable to
`%LOCALAPPDATA%\Programs\FirefoxAlwaysOnTop\always_on_top.exe` before
registering it for the current Windows user. Use `--binary-dir DIRECTORY` to
choose a different copy destination. Keep the installed executable at its
registered path.

#### LibreWolf on Windows

You can choose a manifest directory for LibreWolf (or another Firefox-based
browser) with `--manifest-dir`:

```powershell
.\build\Release\always_on_top.exe --install --with-binary `
  --manifest-dir "$env:APPDATA\LibreWolf\NativeMessagingHosts"
```

On Windows, the installer registers the manifest's chosen path in the current
user's Mozilla native-messaging registry key; the directory name itself is
arbitrary. The executable is copied to its standard user location described
above. Keep the installed executable at its registered path.

## Prebuilt binaries

Releases include Linux x86-64 and Windows x64 binaries plus `SHA256SUMS`.
Download from the [latest Codeberg release](https://codeberg.org/marvin1099/FireFoxAlwaysOnTop/releases/latest)
or the [GitHub mirror](https://github.com/marvin1099/FireFoxAlwaysOnTop/releases/latest).
For a downloaded executable, use `--install --with-binary` to copy it into a
stable per-user location before registration; `--install` alone records the
downloaded file's current path.

## Tests and CI

CI tests Linux and Windows only. macOS is unsupported.

## Native messaging behavior

Firefox passes a framed request over standard input/output. On success, the host closes the one-shot channel without a response because the extension uses that disconnect to update its icon; errors return framed JSON.

## License

Licensed under the GNU Affero General Public License, version 3 only (AGPL-3.0-only). See [LICENSE](LICENSE).
