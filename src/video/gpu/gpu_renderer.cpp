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

#include "video/gpu/gpu_renderer.hpp"

#include <algorithm>

#include "video/gpu/gpu_painter.hpp"
#include "video/gpu/gpu_texture.hpp"
#include "video/gpu/gpu_video_system.hpp"

GPURenderer::GPURenderer(GPUVideoSystem& video_system, bool is_screen) :
  m_video_system(video_system),
  m_is_screen(is_screen),
  m_painter(new GPUPainter(video_system, is_screen)),
  m_texture(),
  m_texture_logical_size(0, 0),
  m_texture_format(-1)
{
}

GPURenderer::~GPURenderer()
{
}

void
GPURenderer::ensure_target()
{
  const Size logical = m_video_system.get_viewport().get_screen_size();
  const int format = static_cast<int>(m_video_system.swapchain_format());
  if (m_texture && logical == m_texture_logical_size && format == m_texture_format)
    return;

  const int w = std::max(1, logical.width / LIGHTMAP_DIV);
  const int h = std::max(1, logical.height / LIGHTMAP_DIV);
  // Same format as the scene target so the cached blend pipelines apply.
  m_texture.reset(new GPUTexture(&m_video_system, w, h,
                                 static_cast<SDL_GPUTextureFormat>(format)));
  m_texture_logical_size = logical;
  m_texture_format = format;
}

void
GPURenderer::start_draw()
{
  if (m_is_screen)
  {
    m_video_system.begin_screen_pass();
  }
  else
  {
    ensure_target();
    m_video_system.begin_lightmap_pass(static_cast<GPUTexture&>(*m_texture));
  }
}

void
GPURenderer::end_draw()
{
  m_video_system.end_screen_pass();
}

Painter&
GPURenderer::get_painter()
{
  return *m_painter;
}

Rect
GPURenderer::get_rect() const
{
  if (!m_is_screen && m_texture)
    return Rect(0, 0, m_texture->get_image_width(), m_texture->get_image_height());
  return m_video_system.get_viewport().get_rect();
}

Size
GPURenderer::get_logical_size() const
{
  return m_video_system.get_viewport().get_screen_size();
}
