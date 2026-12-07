//  SuperTux
//  Copyright (C) 2026 SuperTux-HD contributors
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with this program.  If not, see <http://www.gnu.org/licenses/>.

#pragma once

#include <memory>

#include "video/renderer.hpp"
#include "video/texture_ptr.hpp"

class GPUVideoSystem;
class GPUPainter;

/** Screen renderer (is_screen) or lightmap renderer.

    The screen renderer opens the frame's scene pass. The lightmap
    renderer owns a reduced-size render-target texture (logical screen
    size / LIGHTMAP_DIV, like GLTextureRenderer upstream); the Compositor
    draws the light canvas into it, then samples it with Blend::MOD in the
    screen pass, i.e. before any FSR/HDR post pass. */
class GPURenderer final : public Renderer
{
public:
  /** Lightmap resolution divisor (matches upstream GLVideoSystem). */
  static constexpr int LIGHTMAP_DIV = 5;

  /** @param is_screen  false for the lightmap renderer (texture target). */
  GPURenderer(GPUVideoSystem& video_system, bool is_screen);
  ~GPURenderer() override;

  virtual void start_draw() override;
  virtual void end_draw() override;

  virtual Painter& get_painter() override;

  virtual Rect get_rect() const override;
  virtual Size get_logical_size() const override;

  /** The lightmap texture (null for the screen renderer, or before the
      first start_draw()). */
  virtual TexturePtr get_texture() const override { return m_texture; }

private:
  /** (Re)create the lightmap texture when the viewport or swapchain
      format changed since the last frame. */
  void ensure_target();

private:
  GPUVideoSystem& m_video_system;
  const bool m_is_screen;
  std::unique_ptr<GPUPainter> m_painter;
  TexturePtr m_texture;
  Size m_texture_logical_size;
  int m_texture_format;

private:
  GPURenderer(const GPURenderer&) = delete;
  GPURenderer& operator=(const GPURenderer&) = delete;
};
