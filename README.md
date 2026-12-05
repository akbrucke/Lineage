![GitHub Release](https://img.shields.io/github/v/release/akbrucke/Lineage?color=%23FE5D26) [![Windows](https://custom-icon-badges.demolab.com/badge/Windows-0078D6?logo=windows11&logoColor=white)](#) [![Arch Linux](https://img.shields.io/badge/Arch%20Linux-1793D1?logo=arch-linux&logoColor=fff)](#)

# Lineage
Dual-stage true peak mastering limiter, vibe-coded and then refined with a human touch  

## The Heart of Lineage: Zero-Clipping Architecture  

Conventional brickwall limiters either rely on hard waveshaping (which introduces audible harmonic distortion and high-frequency brittleness) or apply heavy single-envelope gain reduction that dulls transients and collapses stereo depth. Lineage eliminates both compromises through a linear-gain, dual-stage true-peak architecture:  

### Oversampled Sidechain, Untouched 1x Audio Path  

True-peak inter-sample detection runs on a 4x oversampled sidechain while your main stereo audio remains at its native 1x sample rate. There are no anti-aliasing filter ripples, phase shifts, or high-frequency smearing introduced into the signal path.  

* **Stage 1 - Transient-Aware Primary Limiting:** A 3-band spectral analyzer separates fast percussive spikes from sustained program energy, allowing rapid transient attenuation to recover immediately without dragging down the body of guitars, vocals, or bass.  

* **Stage 2 — Cosine-Ramped Post-Overshoot Trim:** A second 4x true-peak detector monitors the output of Stage 1 and catches any residual inter-sample peaks using smooth, Hann-windowed cosine gain dips. Because Stage 2 only trims isolated sub-millisecond overshoots with strictly stereo-linked linear gain, zero clipping occurs and stereo imaging remains rock solid under extreme loudness.  

## Signal Flow & Interface  

Lineage processes stereo audio through an input gain stage, a dual-stage true-peak limiter core, a real-time Opus 128k codec audition path, and a precision output dither processor.  

The workspace is organized into a top header bar, a recessed real-time Gain Reduction trace screen, two primary limiting control cards, and a right-hand calibrated metering and dither column.  

## Auditioning Tools  

* **Transient Solo:** Isolates the transient gain-reduction delta signal so you can audition exactly how much percussive energy is being attenuated and fine-tune Transient Split and Transient Release by ear.  

* **OPUS 128k:** Engages a real-time 128 kbps Opus encode/decode audition path with a sample-accurate dry delay line for click-free A/B comparison. Use this mode alongside the OUT TP meter to verify whether your Ceiling setting leaves enough headroom to absorb MDCT reconstruction overshoots on streaming platforms.  

## Calibrated Metering & Output Dither  

The right-hand column provides mastering-grade true-peak and loudness metering calibrated to ITUR BS.1770-4 alongside selectable word-length reduction.  

## Screenshots  

<img width="840" height="584" alt="Lineage" src="https://github.com/user-attachments/assets/a26060ac-44d2-45f7-beeb-7217a060a572" />  

## Installation
Currently, Lineage is released for Windows (VST3, CLAP) and Linux (CLAP). Mac releases coming soon. To grab the latest prebuilt release, head to the [releases page.](https://github.com/akbrucke/Lineage/releases) Included with the release download is a thorough user manual.  

If building from source, Lineage uses CMake and automatically fetches JUCE (`9.0.5`), OPUS (`v1.5.2`), and CLAP (if needed) during configuration.   

## Building from Source (Windows)  

### Prerequisites
* **Git**
* **CMake 3.22 or newer**
* **Visual Studio 2022** (Community Edition or newer) with the **Desktop development with C++** workload installed

### Build Steps

1. Clone the repository
   
2. Open a terminal in the root folder and run  
`cmake -B build -G "Visual Studio 17 2022" -A x64`  
And then compile the release build:  
`cmake --build build --config Release`

3. Locate & Install the VST3/CLAP Plugin  
The finished VST3 bundle/CLAP plugin will be located in `build\Lineage_artefacts\Release`  
Copy `Lineage.vst3` into your system VST3 folder so your DAW can detect it.  
On Windows, this would be: `C:\Program Files\Common Files\VST3\`  
Or, for CLAP, copy `Lineage.clap` into `C:\Program Files\Common Files\CLAP`  

## Building from Source (macOS, Apple silicon, VST3)

### Prerequisites
* **Xcode Command Line Tools**  
* **Homebrew**  
* **CMake 3.22 or newer**  
* **Ninja**  
(Full Xcode is not required)  

### Build Steps

1. Clone the repository  

2. Open a terminal in the root folder and run  
`cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release`   
then `cmake --build build`  

3. Locate & Install the VST3/AU Plugin  
The finished VST3/AU bundles will be located in `build\Lineage_artefacts\Release`  
Copy `Lineage.vst3` into your system VST3 folder so your DAW can detect it.  
On macOS, this would be: `~/Library/Audio/Plug-Ins/VST3/`  
Or, for AU, copy `Lineage.component` into `~/Library/Audio/Plug-Ins/Components/`  

- *Note that macOS AU builds are untested currently*  

## Building from Source (Linux, CLAP)  

### Prerequisites  

- Lineage requires standard C++ build tools along with X11, FreeType, ALSA, and WebKit/GTK to compile CLAP targets on Linux. The CMakeLists.txt automatically fetches JUCE, OPUS, and CLAP.  

### Build Steps  

1. Clone the repository  

2. Open a terminal in the root folder and run:  
`cmake -B build -DCMAKE_BUILD_TYPE=Release`  
And then compile the CLAP release target:  
`cmake --build build --config Release --target Lineage_CLAP`  

3. Locate & Install the CLAP Plugin  
The finished CLAP binary will be located at `build/Lineage_artefacts/Release/CLAP/Lineage.clap`  
Copy `Lineage.clap` into your local CLAP folder so your DAW can detect it:  
`~/.clap` 

## Changelog  
Lineage V1.00 (Built December 5th, 2026)  
-Released  
