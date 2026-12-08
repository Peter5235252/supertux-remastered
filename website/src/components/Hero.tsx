import { Download, Play } from 'lucide-react'
import { usePlatform } from '../hooks'
import { asset, detectAndroid } from '../lib'
import { PLAY_URL, PLATFORM_META, SHOTS, WORLDS } from '../data'
import { Shot } from './ui'
import { Snowfall } from './Snowfall'

const TOTAL_LEVELS = WORLDS.reduce((sum, world) => sum + world.levels, 0)

const FACTS = [
  [String(TOTAL_LEVELS), 'levels in four worlds'],
  ['73', 'music tracks'],
  ['5', 'platforms, browser included'],
  ['GPL-3.0', 'free and open source'],
]

export function Hero() {
  const platform = usePlatform()
  const target = detectAndroid() ? 'Android' : PLATFORM_META[platform].short
  const night = SHOTS.nightChill

  return (
    <section className="hero" id="top">
      <Snowfall className="hero__snow" />
      <div className="hero__grid container">
        <div className="hero__copy">
          <h1 className="hero__title" aria-label="SuperTux Remastered">
            <img
              src={asset('/brand/supertux-logo.png')}
              alt=""
              className="hero__logo"
              width={356}
              height={200}
            />
            <span>Remastered</span>
          </h1>
          <p className="hero__tagline">The classic penguin platformer, running on a modern renderer.</p>
          <p className="hero__sub">
            It’s SuperTux 2 with a new graphics backend: Vulkan, Direct3D 12, Metal and WebGPU.
            Same levels, same music, original artwork.
          </p>
          <div className="hero__actions">
            <a href="#install" className="button button--primary button--large">
              <Download size={18} aria-hidden="true" />
              Get it for {target}
            </a>
            <a href={PLAY_URL} className="button button--outline button--large">
              <Play size={17} aria-hidden="true" />
              Play in your browser
            </a>
          </div>
          <p className="hero__note">
            A rolling test build from one hobbyist. Expect rough edges.
          </p>
        </div>

        <Shot
          src={asset(night.file)}
          alt={night.alt}
          caption={night.level}
          world={night.world}
          className="hero__shot"
          priority
        />
      </div>

      <dl className="facts container">
        {FACTS.map(([value, label]) => (
          <div key={label}>
            <dt>{value}</dt>
            <dd>{label}</dd>
          </div>
        ))}
      </dl>
    </section>
  )
}
