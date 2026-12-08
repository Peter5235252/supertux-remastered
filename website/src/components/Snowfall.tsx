import { useEffect, useRef } from 'react'

type Flake = { x: number; y: number; size: number; speed: number; drift: number; phase: number; alpha: number }

/** Square pixel flakes, like the ones in the game. Static when the user prefers reduced motion. */
export function Snowfall({ className }: { className?: string }) {
  const canvasRef = useRef<HTMLCanvasElement | null>(null)

  useEffect(() => {
    const canvas = canvasRef.current
    const context = canvas?.getContext('2d')
    if (!canvas || !context) return

    const reducedQuery = window.matchMedia('(prefers-reduced-motion: reduce)')
    let width = 0
    let height = 0
    let flakes: Flake[] = []
    let frame = 0
    let running = false

    const make = (initial: boolean): Flake => ({
      x: Math.random() * width,
      y: initial ? Math.random() * height : -8,
      size: Math.random() > 0.8 ? 4 : 2,
      speed: 0.25 + Math.random() * 0.5,
      drift: (Math.random() - 0.5) * 0.25,
      phase: Math.random() * Math.PI * 2,
      alpha: 0.35 + Math.random() * 0.55,
    })

    const resize = () => {
      const rect = canvas.getBoundingClientRect()
      width = Math.max(1, Math.round(rect.width))
      height = Math.max(1, Math.round(rect.height))
      canvas.width = width
      canvas.height = height
      const count = Math.min(90, Math.round((width * height) / 14000))
      flakes = Array.from({ length: count }, () => make(true))
    }

    const draw = (time: number) => {
      context.clearRect(0, 0, width, height)
      for (const flake of flakes) {
        if (!reducedQuery.matches) {
          flake.y += flake.speed
          flake.x += flake.drift + Math.sin(time / 1600 + flake.phase) * 0.12
          if (flake.y > height + 8) Object.assign(flake, make(false))
        }
        context.fillStyle = `rgba(232, 247, 255, ${flake.alpha})`
        context.fillRect(Math.round(flake.x), Math.round(flake.y), flake.size, flake.size)
      }
      if (running && !reducedQuery.matches) frame = window.requestAnimationFrame(draw)
    }

    const start = () => {
      if (running) return
      running = true
      frame = window.requestAnimationFrame(draw)
    }
    const stop = () => {
      running = false
      window.cancelAnimationFrame(frame)
    }

    resize()
    draw(0)
    const observer = new IntersectionObserver((entries) => {
      if (entries.some((entry) => entry.isIntersecting)) start()
      else stop()
    })
    observer.observe(canvas)
    const onResize = () => {
      resize()
      draw(0)
    }
    window.addEventListener('resize', onResize)

    return () => {
      stop()
      observer.disconnect()
      window.removeEventListener('resize', onResize)
    }
  }, [])

  return <canvas ref={canvasRef} className={className} aria-hidden="true" />
}
