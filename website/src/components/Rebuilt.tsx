import { usePlatform } from '../hooks'
import type { Platform } from '../data'
import { cn, detectAndroid } from '../lib'
import { SectionHeading } from './ui'

const BACKENDS: Array<{ id: Platform | 'android' | 'web'; name: string; api: string; shaders: string; note: string }> = [
  { id: 'linux', name: 'Linux', api: 'Vulkan', shaders: 'SPIR-V', note: 'Tested on an NVIDIA GPU and under Mesa’s software driver.' },
  { id: 'windows', name: 'Windows', api: 'Direct3D 12', shaders: 'DXIL', note: 'Falls back to Vulkan if there’s no D3D12 device.' },
  { id: 'macos', name: 'macOS', api: 'Metal', shaders: 'MSL', note: 'Universal app. No MoltenVK in the bundle.' },
  { id: 'android', name: 'Android', api: 'Vulkan', shaders: 'SPIR-V', note: 'Through SDL_GPU, like Linux.' },
  { id: 'web', name: 'Browser', api: 'WebGPU', shaders: 'WGSL', note: 'Falls back to WebGL 2 on its own.' },
]

const DETAILS = [
  {
    title: 'No OpenGL on desktop',
    body: 'The old SDL and OpenGL backends are deleted. The settings menu names the backend you’re actually using.',
  },
  {
    title: 'FSR 1.0 upscaling',
    body: 'Renders the game world at a lower resolution and upscales it. The HUD and menus stay sharp. It’s in the options menu.',
  },
  {
    title: 'HDR output',
    body: 'Desktop builds use it when the display reports HDR. It never turns on in the browser.',
  },
  {
    title: 'More accessibility options',
    body: 'Colorblind modes, captions, text scale, a high-contrast HUD, fewer flashes and an assist mode.',
  },
]

export function Rebuilt() {
  const platform = usePlatform()
  const current = detectAndroid() ? 'android' : platform

  return (
    <section className="section" id="renderer">
      <div className="container">
        <SectionHeading
          kicker="Under the hood"
          title="Same game, new renderer"
          lede="Every frame goes through SDL_GPU to your system’s native graphics API. The game itself is still SuperTux 2."
        />

        <table className="backends">
          <caption className="visually-hidden">Graphics API and shader format for each platform</caption>
          <thead>
            <tr>
              <th scope="col">Platform</th>
              <th scope="col">Graphics API</th>
              <th scope="col">Shaders</th>
              <th scope="col">Notes</th>
            </tr>
          </thead>
          <tbody>
            {BACKENDS.map((row) => (
              <tr key={row.id} className={cn(row.id === current && 'is-current')}>
                <th scope="row">
                  {row.name}
                  {row.id === current && <span className="tag">your system</span>}
                </th>
                <td data-label="API">{row.api}</td>
                <td data-label="Shaders">{row.shaders}</td>
                <td data-label="Notes">{row.note}</td>
              </tr>
            ))}
          </tbody>
        </table>

        <ul className="details">
          {DETAILS.map((item) => (
            <li key={item.title}>
              <h3>{item.title}</h3>
              <p>{item.body}</p>
            </li>
          ))}
        </ul>
      </div>
    </section>
  )
}
