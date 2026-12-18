# Geometry - KWin Display Geometry Correction

A per-display geometry correction effect for KDE Plasma 6 and KWin 6.
Adjust the shape, position, and size of the composited image independently
on each display.

This project is a fork of the original kwin-effect-crt project by maxib0n.
It retains the original attribution while evolving the effect into a
dedicated geometry correction tool.

## Features

- Per-display targeting
- Horizontal and vertical position and size adjustment
- Image rotation and rotation-center adjustment
- Horizontal and vertical skew and trapezoid correction
- Independent left, right, top, and bottom extents
- Independent curvature adjustment on all four edges
- Independent corner rounding
- Individual image insets
- Geometry profiles with save, load, import, and export

## Requirements

- KDE Plasma 6 / KWin 6 with OpenGL compositing
- Qt 6
- KDE Frameworks 6
- Extra CMake Modules
- KWin development files
- libepoxy development files
- CMake and a C++20 compiler

## Build and install

Clone this repository:

    git clone https://github.com/MetalBlimp/kwin-effect-geometry.git
    cd kwin-effect-geometry

Build and install:

    ./build-and-install.sh

The script configures a Release build, compiles the effect and configuration
module, and installs them under /usr. Administrative privileges are required
only for installation.

Log out and back in after installation to reload KWin's plugins.

## Usage

1. Open System Settings and navigate to Desktop Effects.
2. Find and enable Geometry.
3. Open its configuration module.
4. Select the target display and adjust its geometry.

The effect is disabled by default.

## Profiles

Profiles can be saved and loaded from the configuration module. They can also
be imported and exported using the .crtprofile.ini file format.

## Development

Configure and build without installing:

    cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel

## AI-Assisted Development

AI tools were used extensively as development aids during this project's development. OpenAI ChatGPT assisted with code exploration, implementation, refactoring, debugging, and documentation.

I directed the project's goals and design decisions, evaluated proposed changes, and iteratively tested and refined the implementation in my own KDE/KWin environment.

I remain responsible for the project's final implementation, behavior, and ongoing maintenance.

## Contributions Welcome!

Human contributions, feedback, and collaboration are very welcome! Whether you have ideas for improvements, find a bug, want to suggest a feature, or are interested in contributing code, your input is appreciated.

You do not need to use AI tools to contribute. Contributions from developers and users alike are valued, and all suggestions will receive consideration.

Please feel free to open an issue to discuss an idea or report a problem, or submit a pull request if you'd like to contribute directly.

## License

GPL-3.0-or-later. See the LICENSE file.
