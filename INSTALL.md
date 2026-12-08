Install instructions for SuperTux - <https://supertux.org/>
====================================================================
Last update: December 2026 (SuperTux Remastered)

Categories:
- [Binaries](#binaries)
  - [Releases](#releases)
  - [Test builds](#test-builds)
- [Compiling](#compiling)
  - [Requirements](#requirements)
  - [Unix and Unix-like (Linux/MacOS/\*BSD)](#linuxunix-using-cmake)
  - [Windows](#windows-using-cmake-and-visual-studio)

Binaries
--------

### Releases

This fork has no stable releases. Upstream SuperTux provides precompiled
binaries of its releases at <https://supertux.org/download.html>. For this
fork, use the rolling test builds (next section). If there are no prebuilt
binaries for your platform, then you might still be able to compile the source
code yourself. In this case read the next sections.

### Test builds

Binaries are generated automatically whenever code lands on `main`. The
`Game Binaries` and `Android` workflows build them with GitHub Actions and the
`test-build` release holds the newest ones: Linux portable tarball, Windows
portable zip, macOS universal tarball, and (once signing secrets exist)
Android APKs. See the [README](README.md#download-and-play-test-builds) for
one-line install commands. The `WebAssembly` workflow publishes the browser
build to GitHub Pages.

Alternatively, if you have a GitHub account, you may find per-run artifacts on the
[Actions page](https://github.com/Peter5235252/supertux-remastered/actions/workflows/);
click on any entry in the list, then scroll down to the Artifacts section.
Note that this only works if you are logged in to GitHub.

Compiling
---------

<sub>Tip: You may take inspiration from the [workflow files](.github/workflows).</sub>

### Requirements

To build SuperTux from source, you need to have a number of tools and
libraries installed.

One of these tools is CMake (3.22 or newer, as `CMakeLists.txt` requires; the
latest version is preferred). A C++17 compiler is needed (CI builds with GCC on
Linux, MSVC on Windows and Apple Clang on macOS).

SDL3, SDL3_image and SDL3_ttf are required. CI and the local harness use SDL
3.4.x (vcpkg currently resolves SDL 3.4.22, SDL_image 3.4.10, SDL_ttf 3.2.2);
the code has guards for SDL 3.2.x but older than 3.4 is not tested. Rendering
goes through SDL_GPU, so a Vulkan (Linux), Direct3D 12 (Windows) or Metal
(macOS) capable driver is needed to play.

The libraries are listed in the [vcpkg manifest file](vcpkg.json).
- On Linux, install the development package for all of those libraries.
  In debian, these are usually the library name with the prefix `lib` and
  the suffix `-dev`. So, for example, you'd want to install `libvorbis-dev`
  instead of `libvorbis`
- On Windows, you can use vcpkg with the `x64-windows` or `x86-windows` triplet.

**Note:** If you are having issues compiling SuperTux, feel free to
report issues to our bug tracker on GitHub, or contact us on [IRC or Discord](README.md#community).

For ease of use, here are some installation lines for some Linux distributions:

- Ubuntu 26.04 or later (earlier releases ship no SDL3 packages; on Ubuntu 24.04 build SDL3 from source as `tools/local-build.sh deps` does, see [docs/building-locally.md](docs/building-locally.md)):
  ```
  sudo apt-get update && sudo apt-get install -y cmake build-essential libogg-dev libvorbis-dev libopenal-dev libsdl3-dev libsdl3-image-dev libfreetype6-dev libraqm-dev libcurl4-openssl-dev libharfbuzz-dev libfribidi-dev libglm-dev zlib1g-dev libfmt-dev libsdl3-ttf-dev libphysfs-dev
  ```

* Fedora:
  ```
  sudo dnf install -y cmake gcc gcc-c++ make git ninja-build libogg-devel libvorbis-devel openal-soft-devel SDL3-devel SDL3_image-devel SDL3_ttf-devel freetype-devel libraqm-devel libcurl-devel harfbuzz-devel fribidi-devel glm-devel zlib-devel fmt-devel physfs-devel
  ```

- ArchLinux (using sudo, as of August 28th 2024)
  ```
  sudo pacman -S cmake base-devel libogg libvorbis openal sdl3 sdl3_image sdl3_ttf freetype2 libraqm curl openssl harfbuzz fribidi glm zlib fmt physfs
  ```

### Linux/UNIX using CMake

SuperTux uses CMake to generate a set of Makefiles for the build
process. To generate these Makefiles and build SuperTux, perform the
following steps:

1. `cd` to the directory where you unpacked the SuperTux source
   archive, i.e. to the directory containing `src` and `data`.

2. If you cloned this repo using git run `git submodule update --init`
   to fetch/update submodules. `--recursive` also works but additionally
   downloads the very large SDL trees nested inside `external/XDL_wgpu`, which
   only the WebAssembly build uses (CI does use `--recursive`).
   (If you got this version of Supertux from an archive,
   submodules should already be included in the package.)

3. Create and change to a new, empty build directory by running `mkdir
   build` and then `cd build`.

4. Run `cmake ..` to create the Makefiles needed to build SuperTux
   with standard options. If you are missing any libraries needed to
   build SuperTux, install those first, then try running CMake again.
   See below for instructions on how to change to standard options.
   - Pass `-DCMAKE_BUILD_TYPE=Release` to build the executable with
     release options.
   - Pass `-GNinja` to use the Ninja build system, which is generally
     faster than traditional Makefiles. You need to have `ninja-build`
     installed in order to do this.

5. Type `cmake --build .` to start the build process.

6. At this point, the game should work by running `./supertux2`
  - If you want to install it to your system, you can run
    `cmake --install .` with superuser privileges.

To build the browser version, see "WebAssembly" in
[docs/building-locally.md](docs/building-locally.md) (emsdk 6.0.3, pinned in
`.github/workflows/wasm.yml`). Unit tests: `-DBUILD_TESTING=ON`, see
[tests/README.md](tests/README.md).

Here are some SuperTux specific CMake options:

- `-DBUILD_DOCUMENTATION=ON`
  : Enables building documentation. Requires downloading and installing
  [Doxygen](https://www.doxygen.nl/index.html) as an additional dependency.
  Adds the `supertux2_doc` target (`cmake --build . --target supertux2_doc`),
  or run "doxygen docs/Doxyfile" from the build directory.

- `-DENABLE_DISCORD=ON`
  : Enables compiling the Discord integration in SuperTux. You may re-disable
  the integration later by replacing "ON" with "OFF".

- `-DWARNINGS=ON`
  : Enable all warnings. The CI enables this option, so it might be useful to
  keep this option activated during development.

- `-DWERROR=ON`
  : Treat all warnings as errors. The CI enables this option, so it might be
  useful to enable this option and to recompile before opening a pull request.

### Shaders (only when editing `data/shader/*.vert` / `*.frag`)

The GPU renderer loads precompiled shaders that are committed next to their GLSL
sources: SPIR-V (`.spv`, Vulkan), MSL (`.msl`, Metal), DXIL (`.dxil`, Direct3D 12) and WGSL (`.wgsl`, WebGPU in the browser build).
You do not need any shader tools to build or run the game. After changing GLSL, run
`tools/build_shaders.sh` and commit the regenerated files; `tools/build_shaders.sh --check`
(also run by the `Shaders` CI workflow) fails if the committed files are stale. Needed:

- `glslc` (shaderc) to compile GLSL to SPIR-V,
- `spirv-cross` to translate SPIR-V to MSL and HLSL,
- `dxc` to compile that HLSL to DXIL. Use Microsoft's Linux release tarball from
  `microsoft/DirectXShaderCompiler` (CI pins v1.8.2505.1); the distro build can crash.
  Point the script at it with `DXC=/path/to/bin/dxc LD_LIBRARY_PATH=/path/to/lib`.
- `naga` to translate SPIR-V to WGSL: `cargo install naga-cli --version 31.0.1 --locked`
  (point the script at it with `NAGA=...` if it is not on `PATH`).

On Ubuntu 24.04: `sudo apt install glslc spirv-cross spirv-tools`. The output depends
on tool versions, so use those (glslc 2023.8, spirv-cross 2021.01.15, dxc 1.8.2505.1,
naga 31.0.1) if you want the check to pass.

### Windows using CMake and Visual Studio

To build SuperTux on Windows with Visual Studio, you will need:
- An IDE of your choice (optional)
- Visual Studio Community Build Tools (or any edition).
  SuperTux is tested with Visual Studio 17 (2022).
- [CMake](https://cmake.org/download/)
- [vcpkg](https://vcpkg.io)
- [Git](https://git-scm.com/)

Follow the steps to installing vcpkg.

**Note:** If you wish to produce 32-bit builds, replace `x64-windows` with `x86-windows`.

Once dependencies are installed:

1. Unpack the SuperTux source pack or get the source with git (`git clone --recurse-submodules https://github.com/Peter5235252/supertux-remastered.git`).

2. Create a new, empty `build` folder.

3. Open a console window and navigate to the `build` directory.

5. Run `cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows`.

**Make sure to change the path to vcpkg to the actual path to vcpkg on your system!**

Options:
- `-DCMAKE_BUILD_TYPE=Release` creates a Release build, which does not contain debug information and runs faster. You may also produce `Debug` builds, but these run significantly slower. Other options may be available, such as `RelWithDebInfo` and `MinSizeRel`, but they are not tested. [More info](https://cmake.org/cmake/help/latest/variable/CMAKE_BUILD_TYPE.html)
- `-DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT/buildsystems/vcpkg.cmake` tells CMake to use the vcpkg toolchain to load dependencies.
- `-DVCPKG_TARGET_TRIPLET=x64-windows` tells vcpkg to use 64-bit dependencies for Windows. If you are compiling 32-bit executables, replace "x64" with "x86".
- Optionally, you may add `-G "Visual Studio 16 2019"` to force a certain version of Visual Studio if multiple are installed on your system. You can also use Ninja with `-GNinja`

For more CMake options, look at end of the Linux/UNIX build section.

5. You may now build SuperTux by running `cmake --build .`.

6. Install the game to a folder by running `cmake --install . .\SuperTux`
   This will create a folder called SuperTux inside the build directory.

7. You can now run the game by going to that SuperTux folder and
   running `run_supertux2.bat`. You can also use `run_supertux2_portable.bat`
   instead to store configuration files inside of the SuperTux installation.

### Other platforms

If you would like to compile SuperTux for a supported platform that isn't listed here,
you can refer to the [workflow files](.github/workflows).
