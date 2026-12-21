# Firefox Always on Top

A C++ native messaging host for the [Firefox Always on Top extension](https://addons.mozilla.org/en-US/firefox/addon/always-on-top/). It toggles the window under the pointer where the OS and window manager support it.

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

The host registers itself with Firefox. Keep the executable at the registered path.

### Windows

Build with CMake and Visual Studio, then run the executable with `--install`:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
.\build\Release\always_on_top.exe --install
```

Installation registers the host for the current Windows user. Keep the executable at its registered path.

## Prebuilt binaries

Releases include Linux x86-64 and Windows x64 binaries plus `SHA256SUMS`. Download from the [latest release](https://github.com/marvin1099/FireFoxAlwaysOnTop/releases/latest) and run the binary with `--install`.

## Tests and CI

CI tests Linux and Windows only. macOS is unsupported.

## Native messaging behavior

Firefox passes a framed request over standard input/output. On success, the host closes the one-shot channel without a response because the extension uses that disconnect to update its icon; errors return framed JSON.

## License

Licensed under the GNU Affero General Public License, version 3 or (at your option) any later version. See [LICENSE](LICENSE).
