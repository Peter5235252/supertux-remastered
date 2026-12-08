import { SHOTS } from '../data'
import { asset } from '../lib'
import { Shot } from './ui'

export function Story() {
  const shot = SHOTS.journey
  return (
    <section className="section section--band" aria-labelledby="story-title">
      <div className="container story">
        <Shot
          src={asset(shot.file)}
          alt={shot.alt}
          caption={shot.level}
          world={shot.world}
          className="story__shot"
        />
        <div className="story__copy">
          <p className="kicker">The story</p>
          <h2 id="story-title">Penny gets captured</h2>
          <p>
            Tux and Penny are having a picnic on the ice fields of Antarctica. A creature jumps out
            from behind an ice bush, there’s a flash, and Tux falls asleep. When he wakes up, Penny
            is gone and there’s a letter where she was lying.
          </p>
          <blockquote>
            “Tux, my arch enemy! I have captured your beautiful Penny and have taken her to my
            fortress. The path to my fortress is littered with my minions. Give up on the thought of
            trying to reclaim her, you haven’t got a chance!”
            <cite>Nolok</cite>
          </blockquote>
        </div>
      </div>
    </section>
  )
}
