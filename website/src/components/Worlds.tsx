import { SHOTS, WORLDS } from '../data'
import { asset } from '../lib'
import { SectionHeading, Shot } from './ui'

const GALLERY = [SHOTS.outpost, SHOTS.granito, SHOTS.ruin, SHOTS.crystalMine, SHOTS.bonus]

export function Worlds() {
  return (
    <section className="section" id="worlds">
      <div className="container">
        <SectionHeading
          kicker="The game"
          title="Four worlds to cross"
          lede="That’s 107 levels of the original SuperTux design. Every screenshot on this page was captured in the game."
        />

        <div className="worlds">
          <ul className="world-list">
            {WORLDS.map((world) => (
              <li key={world.name}>
                <div className="world-list__head">
                  <h3>{world.name}</h3>
                  <span>{world.levels} levels</span>
                </div>
                <p>{world.blurb}</p>
              </li>
            ))}
          </ul>

          <div className="gallery">
            {GALLERY.map((shot, index) => (
              <Shot
                key={shot.file}
                src={asset(shot.file)}
                alt={shot.alt}
                caption={shot.level}
                world={shot.world}
                className={index === 0 ? 'gallery__wide' : undefined}
              />
            ))}
          </div>
        </div>
      </div>
    </section>
  )
}
