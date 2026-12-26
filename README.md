# BBD Dimension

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

## Building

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

The built plugins are written to `build/BBDDimension_artefacts/Release/`. To automatically copy plugins to your user plugin directory after building, add `-DPLUGIN_COPY_AFTER_BUILD=ON`.

---

## Credits & Third-Party Libraries

- **[JUCE Framework](https://juce.com/) ([GitHub](https://github.com/juce-framework/JUCE))**  
  Cross-platform C++ audio plugin and GUI framework by Raw Material Software Limited.  
  *License: GNU General Public License v3.0 (GPL-3.0) / JUCE Commercial License.*

- **[Steinberg VST3 Interface](https://www.steinberg.net/)**  
  VST is a registered trademark of Steinberg Media Technologies GmbH.

---

## License

Because this project uses the open-source edition of the **JUCE** framework,
it is distributed under the **[GNU General Public License v3.0 (GPL-3.0)](https://www.gnu.org/licenses/gpl-3.0.html)**.

---

## Author

**Hagen Barz** – [hagenbarz.de](https://hagenbarz.de)
