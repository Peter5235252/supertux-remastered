export const REPO_URL = 'https://github.com/Peter5235252/supertux-remastered'
export const RELEASES_URL = `${REPO_URL}/releases/tag/test-build`
export const UPSTREAM_URL = 'https://github.com/SuperTux/supertux'
export const PLAY_URL = 'wasm/supertux2.html'
export const ORIGINAL_SITE = 'https://www.supertux.org'

const ANDROID_APK_BASE = 'https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/'

export const RELEASE = {
  tag: 'test-build',
  label: 'Rolling test build',
  linuxInstaller:
    'https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/supertux-remastered-setup-linux-x86_64',
  linuxInstallerSums:
    'https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/SHA256SUMS',
  linuxPortable:
    'https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/supertux-remastered-linux-portable.tar.gz',
  windowsPortable:
    'https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/supertux-remastered-windows-portable.zip',
  macosUniversal:
    'https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/supertux-remastered-macos-universal.tar.gz',
  androidArm64:
    `${ANDROID_APK_BASE}SuperTux-Android-arm64-v8a.apk`,
  androidArmv7:
    `${ANDROID_APK_BASE}SuperTux-Android-armeabi-v7a.apk`,
  androidX64:
    `${ANDROID_APK_BASE}SuperTux-Android-x86_64.apk`,
  androidX86:
    `${ANDROID_APK_BASE}SuperTux-Android-x86.apk`,
}

export type Platform = 'linux' | 'windows' | 'macos'

export const PLATFORM_META: Record<
  Platform,
  { name: string; short: string; backend: string }
> = {
  linux: { name: 'Linux', short: 'Linux', backend: 'Vulkan' },
  windows: { name: 'Windows', short: 'Windows', backend: 'Direct3D 12' },
  macos: { name: 'macOS', short: 'macOS', backend: 'Metal' },
}

export const DOWNLOADS = {
  linuxInstallerName: 'supertux-remastered-setup-linux-x86_64',
  linuxInstallerSize: '9 MB',
  linuxPortableSize: '275 MB',
  windowsPortableSize: '282 MB',
  macosPortableSize: '288 MB',
}

export const CLI = {
  linux: `mkdir -p ~/SuperTux2 && cd ~/SuperTux2 \\
  && curl -fL --retry 3 -O "${RELEASE.linuxPortable}" \\
  && tar -xzf supertux-remastered-linux-portable.tar.gz \\
  && ./SuperTux-portable/games/supertux2`,
  windows: `$dir = "$env:USERPROFILE\\SuperTux2"
New-Item -ItemType Directory -Force "$dir" | Out-Null
Set-Location "$dir"
Invoke-WebRequest "${RELEASE.windowsPortable}" -OutFile "supertux.zip"
Expand-Archive "supertux.zip" -DestinationPath "." -Force
& (Get-ChildItem -Recurse -Filter supertux2.exe | Select-Object -First 1).FullName`,
  macos: `mkdir -p ~/SuperTux2 && cd ~/SuperTux2 \\
  && curl -fL --retry 3 -O "${RELEASE.macosUniversal}" \\
  && tar -xzf supertux-remastered-macos-universal.tar.gz \\
  && xattr -dr com.apple.quarantine SuperTux.app \\
  && open SuperTux.app`,
}

export const WORLDS = [
  {
    name: 'Icy Island',
    levels: 31,
    blurb: 'Where it starts. Snowdrifts, bridges and a kidnapped Penny.',
  },
  {
    name: 'Rooted Forest',
    levels: 38,
    blurb: 'Roots, ruins and a curse. Also has a five-level Tropical Paradise detour that nobody has playtested yet.',
  },
  {
    name: 'Bonus Island I',
    levels: 30,
    blurb: 'Side levels and secret challenges with no story attached.',
  },
  {
    name: 'Revenge in Redmond',
    levels: 8,
    blurb: 'A retro level pack made for SuperTux’s 20th anniversary.',
  },
] as const

export type Shot = { file: string; level: string; world: string; alt: string }

export const SHOTS: Record<string, Shot> = {
  nightChill: {
    file: '/shots/night-chill.webp',
    level: 'Night Chill',
    world: 'Icy Island',
    alt: 'Tux on a snowy ledge under a moonlit sky in the level Night Chill',
  },
  outpost: {
    file: '/shots/antarctic-outpost.webp',
    level: 'Antarctic Outpost',
    world: 'Icy Island',
    alt: 'Tux crossing a steel bridge in front of snowy mountains in Antarctic Outpost',
  },
  crystalMine: {
    file: '/shots/crystal-mine.webp',
    level: 'The Crystal Mine',
    world: 'Icy Island',
    alt: 'Tux on a small ice floe at dusk in The Crystal Mine',
  },
  journey: {
    file: '/shots/journey-begins.webp',
    level: 'The Journey Begins',
    world: 'Icy Island',
    alt: 'Tux at the start of The Journey Begins, with snowy trees ahead',
  },
  granito: {
    file: '/shots/granito-village.webp',
    level: 'Granito Village',
    world: 'Rooted Forest',
    alt: 'Tux walking through a pine forest in Granito Village',
  },
  ruin: {
    file: '/shots/ancient-ruin.webp',
    level: 'Ancient Ruin',
    world: 'Rooted Forest',
    alt: 'Tux next to a mossy stone pillar in Ancient Ruin',
  },
  bonus: {
    file: '/shots/bonus-arcade.webp',
    level: 'A bonus level',
    world: 'Bonus Island I',
    alt: 'Tux on a hill of ice blocks with bonus blocks overhead in a Bonus Island level',
  },
}

export const FAQS = [
  {
    q: 'Is this an official SuperTux release?',
    a: 'No. It’s an independent hobbyist remaster of SuperTux 2 (the Milestone 2 engine generation), not a sequel and not made by the SuperTux Team. The game, art, music and levels are © 2003–2026 The SuperTux Team and contributors.',
  },
  {
    q: 'What do I need to run it?',
    a: 'At least 4 GB of RAM (8 GB is better) on desktop and Android. Linux needs a Vulkan driver plus SDL3, SDL3_image, SDL3_ttf and OpenAL (the installer tells you what’s missing). Windows needs Direct3D 12 or a Vulkan driver, and macOS needs Metal. There’s no OpenGL path on desktop.',
  },
  {
    q: 'Why does Windows or macOS warn me?',
    a: 'These are rolling, unsigned test builds from one person. Windows SmartScreen: choose More info, then Run anyway. macOS: right-click the app and choose Open the first time. Everything is on the GitHub release, so you can inspect it first.',
  },
  {
    q: 'How well is it tested?',
    a: 'The Linux build runs in CI under a software Vulkan driver and on real hardware. macOS was checked on an Intel Mac. The Direct3D 12 path and the browser’s WebGPU renderer have only run headlessly so far, and Safari, Firefox and phone browsers are untested. Expect glitches, and please report them.',
  },
  {
    q: 'Where does the Linux installer put things?',
    a: 'In ~/.local/share/SuperTux Remastered by default, with a desktop entry and an uninstaller. Saves live in ~/.local/share/supertux2, so they survive updates. It only touches system directories if you pick a system-wide prefix.',
  },
  {
    q: 'Are the HD textures still there?',
    a: 'No. An earlier AI-upscaled texture set caused glitches (opaque rectangles where transparency should be, mis-scaled sprites), so it was removed. The game ships the original artwork. FSR 1.0 upscaling of the game world is still available in the options.',
  },
  {
    q: 'Can I use a controller or make levels?',
    a: 'Yes to both. Keyboard, gamepad and joystick work and every control can be rebound. The level editor and add-on support from SuperTux are still in.',
  },
  {
    q: 'How do I report a bug?',
    a: 'Open a GitHub issue with a screenshot, the level name and the output of supertux2 --version (it includes the commit hash).',
  },
]
