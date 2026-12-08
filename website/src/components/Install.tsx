import { useState } from 'react'
import { ArrowUpRight, Check, Copy, Download, Play, ShieldCheck, Smartphone, Terminal, Usb } from 'lucide-react'
import { CLI, DOWNLOADS, PLATFORM_META, PLAY_URL, RELEASE, RELEASES_URL, type Platform } from '../data'
import { useCopy, usePlatform } from '../hooks'
import { cn, detectAndroid } from '../lib'
import { AndroidUsbInstaller } from './AndroidUsbInstaller'
import { PlatformGlyph, SectionHeading } from './ui'

type Tab = Platform | 'android' | 'web'

const TABS: Array<{ id: Tab; label: string }> = [
  { id: 'linux', label: 'Linux' },
  { id: 'windows', label: 'Windows' },
  { id: 'macos', label: 'macOS' },
  { id: 'android', label: 'Android' },
  { id: 'web', label: 'Browser' },
]

const REQUIREMENTS = [
  ['RAM', '4 GB minimum, 8 GB recommended'],
  ['Linux', 'Vulkan driver, SDL3, SDL3_image, SDL3_ttf, OpenAL'],
  ['Windows', 'Direct3D 12 (or a Vulkan driver)'],
  ['macOS', 'Metal; universal app for Apple Silicon and Intel'],
  ['Browser', 'WebGL 2 or WebGPU, on https or localhost'],
]

function TabIcon({ id }: { id: Tab }) {
  if (id === 'android') return <Smartphone size={16} aria-hidden="true" />
  if (id === 'web') return <Play size={16} aria-hidden="true" />
  return <PlatformGlyph platform={id} />
}

function CommandLine({ platform }: { platform: Platform }) {
  const { copied, copy } = useCopy()
  const command = CLI[platform]
  return (
    <details className="cli">
      <summary>
        <Terminal size={15} aria-hidden="true" /> Prefer the command line?
      </summary>
      <div className="cli__body">
        <pre tabIndex={0}><code>{command}</code></pre>
        <button type="button" className="button button--small button--outline" onClick={() => copy(command)}>
          {copied ? <Check size={14} aria-hidden="true" /> : <Copy size={14} aria-hidden="true" />}
          {copied ? 'Copied' : 'Copy'}
        </button>
      </div>
    </details>
  )
}

function DownloadButton({
  href,
  label,
  size,
  primary,
  download = true,
}: {
  href: string
  label: string
  size?: string
  primary?: boolean
  download?: boolean
}) {
  return (
    <a className={cn('button', primary ? 'button--primary' : 'button--outline')} href={href} {...(download ? { download: true } : {})}>
      <Download size={17} aria-hidden="true" />
      {label}
      {size && <span className="button__meta">{size}</span>}
    </a>
  )
}

// The USB installer pulls its ADB libraries from a CDN, so it only mounts once opened.
function UsbInstall() {
  const [open, setOpen] = useState(false)
  return (
    <details className="cli" onToggle={(event) => setOpen(event.currentTarget.open)}>
      <summary>
        <Usb size={15} aria-hidden="true" /> Install over USB from this page
      </summary>
      {open && <AndroidUsbInstaller />}
    </details>
  )
}

function Panel({ tab }: { tab: Tab }) {
  if (tab === 'linux') {
    return (
      <>
        <h3>Linux (x86_64)</h3>
        <p>
          The graphical installer downloads the current test build from GitHub, checks its SHA-256
          digest, installs it in your home folder and adds a desktop shortcut. No admin rights needed.
        </p>
        <div className="panel__actions">
          <DownloadButton primary href={RELEASE.linuxInstaller} label="Download installer" size={DOWNLOADS.linuxInstallerSize} />
          <DownloadButton href={RELEASE.linuxPortable} label="Portable .tar.gz" size={DOWNLOADS.linuxPortableSize} />
        </div>
        <p className="panel__hint">
          If your browser drops the executable bit, make the file executable in its properties.{' '}
          <a href={RELEASE.linuxInstallerSums} target="_blank" rel="noreferrer">Checksums <ArrowUpRight size={12} aria-hidden="true" /></a>
        </p>
        <CommandLine platform="linux" />
      </>
    )
  }
  if (tab === 'windows') {
    return (
      <>
        <h3>Windows</h3>
        <p>A portable build: unzip it and run supertux2.exe. It uses Direct3D 12 and falls back to Vulkan. There’s no installer yet.</p>
        <div className="panel__actions">
          <DownloadButton primary href={RELEASE.windowsPortable} label="Download portable build" size={DOWNLOADS.windowsPortableSize} />
          <a className="button button--outline" href={RELEASES_URL} target="_blank" rel="noreferrer">
            All release files <ArrowUpRight size={16} aria-hidden="true" />
          </a>
        </div>
        <p className="panel__hint">The build is unsigned. If SmartScreen complains, choose More info, then Run anyway.</p>
        <CommandLine platform="windows" />
      </>
    )
  }
  if (tab === 'macos') {
    return (
      <>
        <h3>macOS</h3>
        <p>A universal app for Apple Silicon and Intel Macs. It renders through Metal.</p>
        <div className="panel__actions">
          <DownloadButton primary href={RELEASE.macosUniversal} label="Download universal app" size={DOWNLOADS.macosPortableSize} />
          <a className="button button--outline" href={RELEASES_URL} target="_blank" rel="noreferrer">
            All release files <ArrowUpRight size={16} aria-hidden="true" />
          </a>
        </div>
        <p className="panel__hint">The build is unsigned. Right-click the app and choose Open the first time.</p>
        <CommandLine platform="macos" />
      </>
    )
  }
  if (tab === 'android') {
    return (
      <>
        <h3>Android</h3>
        <p>
          Download the APK for your phone’s CPU, or install straight from this page over USB.
          Most phones want arm64-v8a.
        </p>
        <div className="panel__actions">
          <DownloadButton primary href={RELEASE.androidArm64} label="arm64-v8a APK" />
          <DownloadButton href={RELEASE.androidArmv7} label="armeabi-v7a" />
          <DownloadButton href={RELEASE.androidX64} label="x86_64" />
          <DownloadButton href={RELEASE.androidX86} label="x86" />
        </div>
        <p className="panel__hint">
          APKs only show up on the release once the maintainer’s signing key is set up. If a link
          404s, that’s why.
        </p>
        <UsbInstall />
      </>
    )
  }
  return (
    <>
      <h3>In your browser</h3>
      <p>
        The game runs as WebAssembly. It uses WebGPU where the browser has it and WebGL 2 otherwise.
        The first visit downloads about 13 MB to get to the title screen and fetches the rest in the
        background. After that it starts from your browser’s cache.
      </p>
      <div className="panel__actions">
        <a className="button button--primary" href={PLAY_URL}>
          <Play size={17} aria-hidden="true" /> Play now
        </a>
        <a className="button button--outline" href={`${PLAY_URL}?renderer=webgl2`}>
          Force WebGL 2
        </a>
      </div>
      <p className="panel__hint">
        Only tested in headless Chromium so far. Safari, Firefox and phone browsers are unverified.
      </p>
    </>
  )
}

export function Install() {
  const detected = usePlatform()
  const [tab, setTab] = useState<Tab>(detectAndroid() ? 'android' : detected)
  const cliPlatform: Platform = tab === 'windows' || tab === 'macos' ? tab : 'linux'

  return (
    <section className="section section--band" id="install">
      <div className="container">
        <SectionHeading
          kicker="Get the game"
          title="Install it, or just play"
          lede={`Rolling test builds from the main branch, published as the “${RELEASE.tag}” release on GitHub. No account, no launcher, no telemetry.`}
        />

        <div className="install">
          <div className="install__panel">
            <div className="tabs" role="tablist" aria-label="Choose your platform">
              {TABS.map((item) => (
                <button
                  key={item.id}
                  type="button"
                  role="tab"
                  id={`tab-${item.id}`}
                  aria-selected={tab === item.id}
                  aria-controls="install-panel"
                  className="tab"
                  onClick={() => setTab(item.id)}
                  onKeyDown={(event) => {
                    const keys = ['ArrowRight', 'ArrowLeft']
                    if (!keys.includes(event.key)) return
                    const index = TABS.findIndex((entry) => entry.id === item.id)
                    const next = TABS[(index + (event.key === 'ArrowRight' ? 1 : TABS.length - 1)) % TABS.length]
                    setTab(next.id)
                    document.getElementById(`tab-${next.id}`)?.focus()
                  }}
                  tabIndex={tab === item.id ? 0 : -1}
                >
                  <TabIcon id={item.id} />
                  {item.label}
                  {detected === item.id && !detectAndroid() && <span className="tab__you">you</span>}
                </button>
              ))}
            </div>
            <div className="panel" id="install-panel" role="tabpanel" aria-labelledby={`tab-${tab}`} key={`${tab}-${cliPlatform}`}>
              <Panel tab={tab} />
            </div>
          </div>

          <aside className="install__side">
            <div className="side-card">
              <h3>Requirements</h3>
              <dl className="specs">
                {REQUIREMENTS.map(([label, value]) => (
                  <div key={label}>
                    <dt>{label}</dt>
                    <dd>{value}</dd>
                  </div>
                ))}
              </dl>
            </div>
            <div className="side-card side-card--note">
              <ShieldCheck size={20} aria-hidden="true" />
              <p>
                The Linux installer only talks to GitHub, to fetch the release you asked for. Builds
                for {PLATFORM_META.windows.name} and {PLATFORM_META.macos.name} are unsigned.
              </p>
            </div>
          </aside>
        </div>
      </div>
    </section>
  )
}
