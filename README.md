# Classic Flanger RE-03

Classic Flanger RE-03 is a reverse engineering of the Kjaerhus Classic Flanger, a studio-quality free flanger plugin. It sounds vintage and analog, bringing a warm and rich character. Suitable for many applications, from your favorite electric guitar, to SFX processing, to vocals and instruments, almost anything you can think of.

RE-03 is a **pixel-level replication** of the original plugin. The DSP algorithm, constants and parameter behavior were decoded instruction-by-instruction from the original 32-bit Delphi/VST2 binary and are reproduced formula-for-formula, while the plugin itself is rebuilt as a modern, cross-platform, multi-format plugin with the original panel layout.

This project is open-source and available for free, allowing users to enjoy the classic flanger sound on their modern DAWs and operating systems.

![Screenshot of Classic Flanger RE-03](Screenshot.png)

## Background

Classic Flanger was part of Classic Series by Kjaerhus Audio, a Danish company that developed audio plugins. The original plugin was released in the early 2000s and became popular for its high-quality sound and user-friendly interface. However, it was discontinued in early 2010s, leaving many users without access to this beloved flanger.

Several DAWs like Acoustica Mixcraft included Classic Flanger as a built-in plugin, but it was only available on Windows, and it only had a 32-bit VST2 version. Modern 64-bit-only DAWs and non-Windows users were left out of the fun.

Years later, in 2026, I (AnClark Liu) decided to reverse engineer the Classic Flanger to bring it back to life. The result is this open-source implementation that reproduces the original algorithm and sound. Now it's available in a modern format, compatible with today's DAWs and operating systems.

## What is replicated

The original binary was disassembled and its DSP reconstructed from the actual instructions and data constants:

- **2x oversampled input stage**: input + feedback + dither runs through a 2nd-order Butterworth low-pass (bilinear transform, ~10 kHz at 44.1 kHz) twice per sample, writing into a 65,536-entry circular delay buffer per channel.
- **Feedback path**: the wet tap is filtered by a dedicated 2-pole resonator before the bipolar feedback gain `1.45 * 2 * (Feedback - 0.5)` is applied. The original contains no clipping or limiting of any kind.
- **LFO**: a 32-bit phase accumulator generating a triangle (`|(int32)(phase - 2^31)| / 2^31 - 0.5`), scaled by the original's 2.05 factor.
- **Dither noise**: the original's LCG noise generator (`state = state * 0x8088405 + 1`, scaled by 2^-32) is added to both channels.
- **Tempo sync**: when Sync is on, the LFO rate is bucketed from `round(384 / BPM)` into power-of-two note divisions, and the phase is re-aligned to the host transport position.
- **Wet/dry and level**: the original gain curves `47.622606821351596^n * 0.125596` with `n = (dB + 24) / 30`.

Every constant (filter coefficients, gain curves, delay/rate mappings, LCG multiplier) is the exact value recovered from the binary. There are two intentional deviations: (1) the tap interpolation fraction uses a signed conversion, because the original zero-extends a 16-bit field there and produces huge spikes when the tap position goes negative; (2) a `tanh()` soft limiter bounds the feedback signal, because the original has no limiter at all and its loop gain exceeds 1 above ~|69%| Feedback, running away exponentially into a howling "wah-wah" scream (the limiter has unity slope at 0, so small-signal behaviour is unchanged). Everything else is identical up to unavoidable x87-vs-SSE ULP-level rounding differences.

An offline validation test (`dsp_validation_test.cpp`) checks the implementation against independently derived expectations from the reverse engineering.

## Parameters

RE-03 exposes the original plugin's 8 parameters with the ranges from the original panel:

| Section    | Parameter | Range            | Notes                                              |
|------------|-----------|------------------|----------------------------------------------------|
| DELAY      | TIME      | 0.1 - 10 ms      | Logarithmic, original tick marks (0.1 .16 ... 10)  |
| MODULATION | SYNC      | off / on         | Tempo-synced LFO rate (note divisions)             |
| MODULATION | RATE      | 0.05 - 10 Hz     | Logarithmic; drives the sync division when Sync on |
| MODULATION | SPREAD    | off / on         | ON inverts the right channel LFO (full stereo)     |
| MODULATION | DEPTH     | 0 - 100 %        | Delay modulation amount                            |
| MODULATION | FEEDBACK  | -100 - +100 %    | Bipolar feedback around 0 %                        |
| OUTPUT     | MIX       | 0 - 100 %        | Dry/wet mix                                        |
| OUTPUT     | LEVEL     | -24 - +6 dB      | Output level                                       |

## Features

- Pixel-faithful recreation of the original Classic Flanger algorithm, constants and behavior.
- Original panel layout (DELAY / MODULATION / OUTPUT) with the original knob scales and tick marks.
- Tempo sync with host transport, plus the original Spread stereo switch.
- Multi-platform support, including Windows, macOS, and Linux.
- Multiple plugin formats, including VST 2.4, VST3, CLAP, LV2 and JACK standalone (optional).
- Advanced preset management system, allowing users to save and load their favorite flanger settings.
- Shipped with a collection of factory presets that cover common flanger styles.

## How to Compile

To compile the Classic Flanger RE-03 plugin, you will need to have the following dependencies installed:

- CMake (version 3.20 or higher)
- A C++ compiler that supports C++20 (e.g., GCC, Clang, MSVC)

1. Clone the repository:

   ```bash
   git clone --recurse-submodules https://github.com/AnClark/ClassicFlanger-RE03.git
   cd ClassicFlanger-RE03
   ```

2. Configure the build:

   ```bash
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ```

3. The compiled plugin will be located in the `build/bin` directory.

### Offline DSP validation test

The DSP core can be built and checked without DPF or any host:

```bash
c++ -std=c++20 -I src dsp_validation_test.cpp src/CoreDSP.cpp -o dsp_test
./dsp_test
```

It verifies filter stability, original constants, parameter mappings (including
the original panel's knob scales), the tap interpolation fix and 1 second of
bounded audio output.

## Build Classic Flanger by Pipeline

This repository includes a Windows cross-build Makefile. CPack handles packaging
for native builds and cross-builds.

### Native build for current platform

Configure and build the project, then create a package with:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target package
```

The package is written to `build/` with a platform-specific name generated by
CPack.

### Cross-build for Windows on Linux / macOS

Another Makefile `Makefile.win32_cross.mk` is for cross-compiling RE-03 for Windows on Linux or macOS. Simply run:

```
make -f Makefile.win32_cross.mk
```

### Dependency check

The cross-build Makefile will report missing dependencies. Inspect the source
and build output for the exact packages required on your platform.

## Tools used

- **Ghidra**: For disassembling and decompiling the original plugin's binary to understand its inner workings and behavior.
- **IDR**: Classic Series were written in Delphi. IDR was used for generating IDC script for recovering Delphi-specific symbols and structures (e.g. `ASCIIString`).
- **Dhrake**: For applying the generated IDC script to the Ghidra project, which helps in understanding the code structure and logic. (You can see Dhrake as a "demangler" for Ghidra, which marks up the Delphi-specific stuffs in a more readable way.)
- **Xiaomi MiMo v2.6 Flash**: For researching the decompiled code, and for assisting in the development process.

## DISCLAIMER

This project is a reverse engineering effort and is not affiliated with Kjaerhus Audio or any of its former employees. The original Classic Flanger plugin was developed by Kjaerhus Audio, and this implementation is an independent recreation based on the original's behavior and sound.

This project is not affiliated with Acoustica LLC, and other manufacturers that included Classic Flanger in their products.

The Kjaerhus logo in the plugin UI is used under fair use for non-commercial purposes, to describe where the original Classic Flanger plugin came from.

## License

This project is licensed under the GPLv3 License. See the [LICENSE](LICENSE) file for details.

Components in `widgets/imgui-ext` and `widgets/imgui-knobs-mod` are licensed under the MIT License, while `widgets/dpf-imgui` is licensed under the ISC License. See the respective LICENSE files in those directories for details.
