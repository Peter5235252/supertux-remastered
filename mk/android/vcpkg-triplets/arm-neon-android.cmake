# Copy of vcpkg's arm-neon-android triplet (baseline dc08455850e5c2ad9f78206872d4d6ddd668c4a6) plus the two
# options below. Overlaid by .github/workflows/android.yml (--overlay-triplets).
set(VCPKG_TARGET_ARCHITECTURE arm)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Android)
set(VCPKG_CMAKE_SYSTEM_VERSION 28)
set(VCPKG_MAKE_BUILD_TRIPLET "--host=armv7a-linux-androideabi")
# The runner's newer CMake synthesizes a C++ "import std" target for ports
# such as openal-soft and scans the host's libstdc++ 15 std.cc with the NDK's
# clang, which fails ("'bits/stdc++.h' file not found"). No dependency needs
# C++ modules, so turn them off for every port built with this triplet.
set(VCPKG_CMAKE_CONFIGURE_OPTIONS -DANDROID_ABI=armeabi-v7a -DANDROID_ARM_NEON=ON -DCMAKE_CXX_MODULE_STD=OFF -DCMAKE_CXX_SCAN_FOR_MODULES=OFF)
