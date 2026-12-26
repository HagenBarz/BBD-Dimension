# BBD Dimension

![BBD Dimension User Interface](docs/screenshot.png)

---

A classic 4-button dual-BBD stereo dimensional chorus audio plugin featuring combinable mode buttons, a 180-degree anti-phase rounded-triangle LFO, frequency-dependent anti-phase cross-mixing for mono-compatible stereo width, and an optional Vintage BBD mode modeling complementary pre-/de-emphasis, NE570-style companding, clock-dependent filtering, and subtle bucket-brigade saturation.

## Features

- **Combinable Mode Matrix (`OFF`, `1`, `2`, `3`, `4`)**: Left-click buttons `1`–`4` to combine multiple modes simultaneously; right-click (or Alt-click) to select a single mode exclusively; click `OFF` to bypass the wet path smoothly.
- **Vintage BBD Mode**: Enables the complete analog-modeled dual-BBD signal path (2:1 compressor / 1:2 expander, 2-pole anti-aliasing and clock-dependent reconstruction filters, asymmetric transfer saturation, and subtle BBD noise/clock texture) calibrated for unity gain.
- **Wet Control**: Defaults to `0.50` for classic insert balance, with continuous adjustment from pure dry (`0.00`) to 100% wet (`1.00`) for send/aux routing.
- **Low-CPU DSP**: Power-of-two delay buffers, 4-point Catmull-Rom cubic interpolation, precomputed filter coefficients, and fast rational approximations.

## Formats

- VST3 (Linux, macOS, Windows)
- LV2 (Linux, macOS, Windows)
- AU (macOS)
- Standalone (Linux, macOS, Windows)

## Downloads & Installation

Prebuilt binaries for **Linux (`x86_64`)**, **macOS (Universal `arm64` + `x86_64`, macOS 11+)**, and **Windows (`x86_64`)** are available on the [Releases](https://github.com/HagenBarz/BBD-Dimension/releases) page as `.zip` archives with matching `.sha256` checksum files.

### Linux (`x86_64`)

```bash
unzip BBD-Dimension-vX.Y.Z-linux-x86_64.zip
cd BBD-Dimension-vX.Y.Z-linux-x86_64
./install.sh
```

Supports `--vst3-only`, `--lv2-only`, `--uninstall`, and `sudo ./install.sh --system`.

Manual plugin folders:
- **VST3:** `~/.vst3/Haba the Jut/`
- **LV2:** `~/.lv2/`
- **Standalone:** `~/.local/bin/BBD Dimension`

### macOS (Universal `arm64` + `x86_64`)

```bash
unzip BBD-Dimension-vX.Y.Z-macos-universal.zip
cd BBD-Dimension-vX.Y.Z-macos-universal
./install.sh
```

Release builds are ad-hoc signed (not Apple-notarized); `./install.sh` automatically clears `com.apple.quarantine`. Use `./install.sh --uninstall` to remove.

Manual plugin folders:
- **VST3:** `~/Library/Audio/Plug-Ins/VST3/Haba the Jut/`
- **AU:** `~/Library/Audio/Plug-Ins/Components/`
- **LV2:** `~/Library/Audio/Plug-Ins/LV2/`
- **Standalone:** `/Applications/BBD Dimension.app`

### Windows (`x86_64`)

Extract `BBD-Dimension-vX.Y.Z-windows-x86_64.zip` and right-click `install.bat` → **Run as administrator** (use `uninstall.bat` to remove).

Manual plugin folders:
- **VST3:** `C:\Program Files\Common Files\VST3\Haba the Jut\`
- **LV2:** `C:\Program Files\Common Files\LV2\`
- **Standalone:** `Standalone\BBD Dimension.exe`

### Verifying Checksums

```bash
# Linux
sha256sum -c BBD-Dimension-vX.Y.Z-linux-x86_64.sha256

# macOS
shasum -a 256 -c BBD-Dimension-vX.Y.Z-macos-universal.sha256
```

```powershell
# Windows (PowerShell)
Get-FileHash .\BBD-Dimension-vX.Y.Z-windows-x86_64.zip -Algorithm SHA256
Get-Content .\BBD-Dimension-vX.Y.Z-windows-x86_64.sha256
```

## Building from Source

### CMake (Recommended, Cross-Platform)

Requirements:

- CMake 3.22+
- A C++17 compiler (GCC/Clang on Linux, Xcode/Clang on macOS, MSVC on Windows)
- JUCE 9 (fetched automatically via CMake `FetchContent`, or pass a local checkout via `-DJUCE_DIR=/path/to/JUCE`)

Configure and build (Release):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The built plugins are written to `build/BBDDimension_artefacts/Release/`. To automatically copy plugins to your plugin directories after building (including VST3 into `.../VST3/Haba the Jut/`), add `-DPLUGIN_COPY_AFTER_BUILD=ON`.

---

## Credits & Third-Party Libraries

- **[JUCE Framework](https://juce.com/) ([GitHub](https://github.com/juce-framework/JUCE))**  
  Cross-platform C++ audio plugin and GUI framework by Raw Material Software Limited.  
  *License: GNU General Public License v3.0 (GPL-3.0) / JUCE Commercial License.*

- **[Steinberg VST3 Interface](https://www.steinberg.net/)**  
  VST is a registered trademark of Steinberg Media Technologies GmbH.

---

## License

Because this project uses the open-source edition of the **JUCE** framework, it is distributed under the **[GNU General Public License v3.0 (GPL-3.0)](LICENSE)**.

---

## Author

**Hagen Barz** – [hagenbarz.de](https://hagenbarz.de)
