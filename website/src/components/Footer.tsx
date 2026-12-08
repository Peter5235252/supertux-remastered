import { ArrowUp } from 'lucide-react'
import { ORIGINAL_SITE, PLAY_URL, REPO_URL, RELEASES_URL, UPSTREAM_URL } from '../data'
import { asset } from '../lib'

const LINKS = {
  Project: [
    ['GitHub repository', REPO_URL],
    ['Releases', RELEASES_URL],
    ['Report an issue', `${REPO_URL}/issues`],
    ['Fork changelog', `${REPO_URL}/blob/main/CHANGELOG-FORK.md`],
    ['Play in browser', PLAY_URL],
  ],
  Credits: [
    ['Attribution', `${REPO_URL}/blob/main/ATTRIBUTION.md`],
    ['AI disclosure', `${REPO_URL}/blob/main/AI_DISCLOSURE.md`],
    ['License (GPL-3.0)', `${REPO_URL}/blob/main/LICENSE.txt`],
    ['Font licenses', 'licenses/fonts.txt'],
    ['SuperTux (upstream)', UPSTREAM_URL],
    ['supertux.org', ORIGINAL_SITE],
  ],
}

export function Footer() {
  return (
    <footer className="site-footer">
      <div className="container site-footer__grid">
        <div className="site-footer__brand">
          <a href="#top" className="brand" aria-label="SuperTux Remastered, back to top">
            <img src={asset('/brand/tux.webp')} alt="" width={28} height={35} />
            <span>SuperTux <em>Remastered</em></span>
          </a>
          <p>
            An independent hobbyist remaster of SuperTux 2. Not an official SuperTux release and not
            affiliated with The SuperTux Team.
          </p>
        </div>

        {Object.entries(LINKS).map(([group, items]) => (
          <nav key={group} aria-label={group}>
            <h2>{group}</h2>
            <ul>
              {items.map(([label, href]) => (
                <li key={label}>
                  <a href={href} {...(href.startsWith('http') ? { target: '_blank', rel: 'noreferrer noopener' } : {})}>
                    {label}
                  </a>
                </li>
              ))}
            </ul>
          </nav>
        ))}
      </div>

      <div className="container site-footer__legal">
        <p>
          SuperTux is © 2003–2026 The SuperTux Team, written by Bill Kendrick, Ingo Ruhnke and
          contributors. Artwork, music, levels and text belong to their creators. Fork code is
          GPL-3.0-or-later and game data is CC-BY-SA. The remaster was largely developed with AI
          agents; the repository documents how. Headings use the game’s own menu font, SuperTux
          Medium, and body text uses Varela Round (SIL OFL).
        </p>
        <a href="#top" className="icon-button" aria-label="Back to top">
          <ArrowUp size={16} />
        </a>
      </div>
    </footer>
  )
}
