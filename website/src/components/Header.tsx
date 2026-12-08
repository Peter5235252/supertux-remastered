import { useEffect, useState } from 'react'
import { Download, Github, Menu, X } from 'lucide-react'
import { useActiveSection, usePlatform, useScrolled } from '../hooks'
import { asset, cn, detectAndroid } from '../lib'
import { PLATFORM_META, REPO_URL } from '../data'

const NAV = [
  { id: 'worlds', label: 'Worlds' },
  { id: 'renderer', label: 'Renderer' },
  { id: 'install', label: 'Install' },
  { id: 'faq', label: 'FAQ' },
]
const SECTION_IDS = NAV.map((item) => item.id)

export function Header() {
  const scrolled = useScrolled(8)
  const active = useActiveSection(SECTION_IDS)
  const platform = usePlatform()
  const [open, setOpen] = useState(false)
  const target = detectAndroid() ? 'Android' : PLATFORM_META[platform].short

  useEffect(() => {
    if (!open) return
    const onKey = (event: KeyboardEvent) => {
      if (event.key === 'Escape') setOpen(false)
    }
    document.addEventListener('keydown', onKey)
    return () => document.removeEventListener('keydown', onKey)
  }, [open])

  return (
    <header className={cn('site-header', (scrolled || open) && 'is-solid')}>
      <div className="site-header__bar container">
        <a href="#top" className="brand" aria-label="SuperTux Remastered, back to top">
          <img src={asset('/brand/tux.webp')} alt="" width={28} height={35} />
          <span>SuperTux <em>Remastered</em></span>
        </a>

        <nav className="site-nav" aria-label="Sections">
          {NAV.map((item) => (
            <a key={item.id} href={`#${item.id}`} aria-current={active === item.id ? 'true' : undefined}>
              {item.label}
            </a>
          ))}
        </nav>

        <div className="site-header__actions">
          <a
            href={REPO_URL}
            target="_blank"
            rel="noreferrer noopener"
            className="icon-button site-header__github"
            aria-label="SuperTux Remastered on GitHub"
          >
            <Github size={18} />
          </a>
          <a href="#install" className="button button--small button--primary site-header__install">
            <Download size={15} aria-hidden="true" />
            Get it for {target}
          </a>
          <button
            type="button"
            className="icon-button menu-toggle"
            aria-label={open ? 'Close menu' : 'Open menu'}
            aria-expanded={open}
            aria-controls="mobile-menu"
            onClick={() => setOpen((value) => !value)}
          >
            {open ? <X size={20} /> : <Menu size={20} />}
          </button>
        </div>
      </div>

      <nav className="mobile-menu" id="mobile-menu" aria-label="Mobile sections" hidden={!open}>
        {NAV.map((item) => (
          <a key={item.id} href={`#${item.id}`} onClick={() => setOpen(false)}>
            {item.label}
          </a>
        ))}
        <a href={REPO_URL} target="_blank" rel="noreferrer noopener">
          GitHub
        </a>
        <a href="#install" className="button button--primary" onClick={() => setOpen(false)}>
          <Download size={16} aria-hidden="true" />
          Get it for {target}
        </a>
      </nav>
    </header>
  )
}
