#!/usr/bin/env bash
#
# Bootstrap the Android project in mk/android with the files SDL3 provides.
#
#   Usage: ./tools/bootstrap-android-project.sh 3.4.2
#
# The version is the SDL3 release tag suffix (release-<version>) and should
# match the native SDL3 the build links against.
#
# SDL ships the Gradle wrapper, proguard rules and the SDLActivity Java classes
# (org.libsdl.app). Those are copied from the matching SDL release into
# mk/android. Files that are tracked in this repository (settings.gradle, the
# wrapper properties, ...) are never overwritten, and files that already exist
# are left alone. The generated files are listed in .gitignore.
#
# This does _NOT_ invoke gradle. Run ./gradlew in mk/android or use Android
# Studio afterwards.

set -euo pipefail

ROOT="$(git rev-parse --show-toplevel)"
OUT="$ROOT/mk/android"

log() { echo -e " \033[32m*\033[0m $*"; }

VER="${1:-}"
if [[ -z "$VER" ]]; then
    echo "Usage: $0 <SDL3 version>   (e.g. 3.4.2)" >&2
    echo "Please pass the SDL3 version." >&2
    exit 1
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
IN="$WORK/SDL/android-project"

log "Cloning SDL ${VER} for android-project!"
git -c advice.detachedHead=false clone --quiet --depth 1 -b "release-${VER}" https://github.com/libsdl-org/SDL.git "$WORK/SDL"

# copy_if_absent <path relative to android-project and to mk/android>
copy_if_absent() {
    local rel="$1"
    local dest="$OUT/$rel"
    if git -C "$ROOT" ls-files --error-unmatch "mk/android/$rel" >/dev/null 2>&1; then
        log "Keeping tracked file mk/android/$rel"
    elif [[ -e "$dest" ]]; then
        log "Keeping existing mk/android/$rel"
    elif [[ -e "$IN/$rel" ]]; then
        mkdir -p "$(dirname "$dest")"
        cp -p "$IN/$rel" "$dest"
        log "Copied mk/android/$rel"
    else
        echo "error: $rel not found in SDL release-${VER}/android-project" >&2
        exit 1
    fi
}

log "Copying over files..."
copy_if_absent "settings.gradle"
copy_if_absent "gradlew"
copy_if_absent "gradle/wrapper/gradle-wrapper.jar"
copy_if_absent "app/proguard-rules.pro"

# SDLActivity and friends. These always have to match the native SDL version,
# so refresh them (org/libsdl is untracked and ignored).
mkdir -p "$OUT/app/src/main/java"
cp -r "$IN/app/src/main/java/." "$OUT/app/src/main/java/"

log "Finished bootstrapping! You may run gradle in mk/android or use Android Studio."
