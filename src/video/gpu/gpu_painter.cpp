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

#include "video/gpu/gpu_painter.hpp"

#include <cmath>

#include "math/util.hpp"
#include "supertux/globals.hpp"
#include "util/log.hpp"
#include "video/drawing_request.hpp"
#include "video/flip.hpp"
#include "video/gpu/gpu_pipeline.hpp"
#include "video/gpu/gpu_texture.hpp"
#include "video/gpu/gpu_video_system.hpp"
#include "video/gradient.hpp"

namespace {

// std140 fragment block: mat3 (48B) + backbuffer/game_time/animate(16B)
// + displacement_animate/is_displacement/blur (16B) = 80 bytes.
struct FragUniforms
{
  float f2uv[12];
  float backbuffer;
  float game_time;
  float animate_x;
  float animate_y;
  float disp_x;
  float disp_y;
  int32_t is_displacement;
  int32_t blur;
};
static_assert(sizeof(FragUniforms) == 80, "FragUniforms must be 80 bytes");

} // namespace

GPUPainter::GPUPainter(GPUVideoSystem& video_system, bool is_screen) :
  m_video_system(video_system),
  m_is_screen(is_screen),
  m_clip_rect{0, 0, 0, 0},
  m_clip_enabled(false)
{
}

void
GPUPainter::clear(const Color& color)
{
  // Only the screen painter owns the clear color; the lightmap painter
  // shares this class but has no pass, and must not clobber it with the
  // ambient color (that turned the whole screen ambient-dark).
  if (m_is_screen)
  {
    m_video_system.clear_color() = color;
    return;
  }

  // Lightmap: its pass is already open (cleared to black), so paint the
  // ambient color over the whole target. Blend::NONE replaces the pixels.
  const Size size = m_video_system.get_viewport().get_screen_size();
  clear_clip_rect();
  std::vector<float> verts;
  verts.reserve(6 * 8);
  push_quad(verts, 0.0f, 0.0f, static_cast<float>(size.width), static_cast<float>(size.height),
            0.0f, 0.0f, 1.0f, 1.0f, color, 1.0f);
  draw_vertices(Blend::NONE, false, m_video_system.white_texture(), nullptr,
                Vector(0.0f, 0.0f), 0, verts.data(), verts.size());
}

void
GPUPainter::set_clip_rect(const Rect& rect)
{
  m_clip_rect = rect.to_sdl();
  m_clip_enabled = true;
}

void
GPUPainter::apply_scissor(SDL_GPURenderPass* pass) const
{
  // Mirror GLPainter: clip rects arrive in logical pixels; map through
  // the viewport rect. Vulkan origin is top (GL flips it explicitly).
  const Rect vprect = m_video_system.render_viewport_rect();
  const Size vpsize = m_video_system.get_viewport().get_screen_size();
  const Uint32 sw = m_video_system.render_target_width();
  const Uint32 sh = m_video_system.render_target_height();

  auto clamp = [](int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
  };

  if (m_clip_enabled && vpsize.width > 0 && vpsize.height > 0)
  {
    const int x = vprect.left + vprect.get_width() * m_clip_rect.x / vpsize.width;
    const int y = vprect.top + vprect.get_height() * m_clip_rect.y / vpsize.height;
    const int w = vprect.get_width() * m_clip_rect.w / vpsize.width;
    const int h = vprect.get_height() * m_clip_rect.h / vpsize.height;
    const SDL_Rect r{clamp(x, 0, static_cast<int>(sw)),
                     clamp(y, 0, static_cast<int>(sh)),
                     clamp(w, 0, static_cast<int>(sw)),
                     clamp(h, 0, static_cast<int>(sh))};
    SDL_SetGPUScissor(pass, &r);
  }
  else
  {
    SDL_Rect full{0, 0, static_cast<int>(sw), static_cast<int>(sh)};
    SDL_SetGPUScissor(pass, &full);
  }
}

void
GPUPainter::push_quad(std::vector<float>& out,
                      float left, float top, float right, float bottom,
                      float uv_left, float uv_top, float uv_right, float uv_bottom,
                      const Color& color, float alpha)
{
  const float verts[6][8] = {
    {left,  top,    uv_left,  uv_top,    color.red, color.green, color.blue, color.alpha * alpha},
    {right, top,    uv_right, uv_top,    color.red, color.green, color.blue, color.alpha * alpha},
    {right, bottom, uv_right, uv_bottom, color.red, color.green, color.blue, color.alpha * alpha},
    {left,  bottom, uv_left,  uv_bottom, color.red, color.green, color.blue, color.alpha * alpha},
    {left,  top,    uv_left,  uv_top,    color.red, color.green, color.blue, color.alpha * alpha},
    {right, bottom, uv_right, uv_bottom, color.red, color.green, color.blue, color.alpha * alpha},
  };
  for (const auto& v : verts)
    out.insert(out.end(), v, v + 8);
}

void
GPUPainter::draw_vertices(Blend blend, bool lines,
                          const GPUTexture* diffuse, const GPUTexture* displacement,
                          const Vector& animate, int blur,
                          const float* data, size_t float_count)
{
  SDL_GPURenderPass* pass = m_video_system.get_pass();
  SDL_GPUCommandBuffer* cmd = m_video_system.get_cmd();
  if (!pass || !cmd)
  {
    m_video_system.report_dropped_draw();
    return;
  }
  if (!diffuse || !diffuse->get_handle())
    return;

  const Uint32 w = m_video_system.render_target_width();
  const Uint32 h = m_video_system.render_target_height();
  if (w == 0 || h == 0)
    return;

  // Coordinates from Canvas are in LOGICAL pixels (viewport screen size),
  // mirroring the GL backend (glViewport(rect) + ortho(logical)). Map to
  // physical pixels via the viewport rect, then to NDC. NDC(-1,-1) lands
  // bottom-left on present, so y-down pixels need ndc_y = 1-2y/h.
  const Rect vprect = m_video_system.render_viewport_rect();
  const Size vpsize = m_video_system.get_viewport().get_screen_size();
  if (vpsize.width <= 0 || vpsize.height <= 0)
    return;
  const float sx = static_cast<float>(vprect.get_width()) / static_cast<float>(vpsize.width);
  const float sy = static_cast<float>(vprect.get_height()) / static_cast<float>(vpsize.height);
  const float fw = static_cast<float>(w);
  const float fh = static_cast<float>(h);
  std::vector<float> ndc(data, data + float_count);
  for (size_t i = 0; i < float_count; i += 8)
  {
    const float phys_x = static_cast<float>(vprect.left) + ndc[i] * sx;
    const float phys_y = static_cast<float>(vprect.top) + ndc[i + 1] * sy;
    ndc[i] = 2.0f * phys_x / fw - 1.0f;
    ndc[i + 1] = 1.0f - 2.0f * phys_y / fh;
  }

  // Blurred fills sample a copy of what the scene pass drew so far.
  // Taken before the upload, since both close and reopen the pass.
  SDL_GPUTexture* backdrop = nullptr;
  if (blur != 0)
  {
    backdrop = m_video_system.ensure_backbuffer_copy();
    if (!backdrop)
      blur = 0;
  }

  // Uploading closes and reopens the pass; fetch it afterwards.
  const Uint32 offset = m_video_system.upload_vertices(ndc.data(), float_count);
  pass = m_video_system.get_pass();
  if (!pass)
    return;

  SDL_BindGPUGraphicsPipeline(pass, m_video_system.pipelines().for_blend(blend, lines));

  SDL_GPUBufferBinding vb{};
  vb.buffer = m_video_system.vertex_buffer();
  vb.offset = offset;
  SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);

  const GPUTexture* disp_tex = displacement && displacement->get_handle() ?
    displacement : m_video_system.clear_texture();
  const GPUTexture* fb_tex = m_video_system.clear_texture();
  SDL_GPUTextureSamplerBinding samplers[3] = {
    {const_cast<GPUTexture*>(diffuse)->get_handle(), const_cast<GPUTexture*>(diffuse)->get_sampler_handle()},
    {const_cast<GPUTexture*>(disp_tex)->get_handle(), const_cast<GPUTexture*>(disp_tex)->get_sampler_handle()},
    {const_cast<GPUTexture*>(fb_tex)->get_handle(), const_cast<GPUTexture*>(fb_tex)->get_sampler_handle()},
  };
  if (backdrop)
  {
    samplers[2].texture = backdrop;
    samplers[2].sampler = m_video_system.get_shared_sampler(true, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
  }
  SDL_BindGPUFragmentSamplers(pass, 0, samplers, 3);

  FragUniforms frag{};
  const float inv_w = 1.0f / static_cast<float>(w);
  const float inv_h = 1.0f / static_cast<float>(h);
  const float f2uv[12] = {
    inv_w, 0.0f, 0.0f, 0.0f,
    0.0f, inv_h, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
  };
  memcpy(frag.f2uv, f2uv, sizeof(f2uv));
  frag.backbuffer = 0.0f;
  frag.game_time = g_game_time;
  frag.animate_x = animate.x;
  frag.animate_y = animate.y;
  frag.disp_x = 0.0f;
  frag.disp_y = 0.0f;
  frag.is_displacement = (displacement && displacement->get_handle()) ? 1 : 0;
  frag.blur = backdrop ? blur : 0;
  SDL_PushGPUFragmentUniformData(cmd, 0, &frag, sizeof(frag));

  apply_scissor(pass);

  SDL_GPUViewport viewport{};
  viewport.x = 0.0f;
  viewport.y = 0.0f;
  viewport.w = static_cast<float>(w);
  viewport.h = static_cast<float>(h);
  viewport.min_depth = 0.0f;
  viewport.max_depth = 1.0f;
  SDL_SetGPUViewport(pass, &viewport);

  const Uint32 vertex_count = static_cast<Uint32>(float_count / 8);
  SDL_DrawGPUPrimitives(pass, vertex_count, 1, 0, 0);
}

void
GPUPainter::draw_texture(const DrawingRequest& draw_req)
{
  auto&& request = std::get<TextureRequest>(draw_req.request);
  if (request.srcrects.size() != request.dstrects.size() ||
      request.srcrects.size() != request.angles.size() ||
      request.srcrects.empty())
    return;

  const auto* texture = static_cast<const GPUTexture*>(request.texture);
  const auto* displacement = static_cast<const GPUTexture*>(request.displacement_texture);
  if (!texture || !texture->get_handle())
    return;

  std::vector<float> verts;
  verts.reserve(request.srcrects.size() * 6 * 8);

  for (size_t i = 0; i < request.srcrects.size(); ++i)
  {
    const float left = request.dstrects[i].get_left();
    const float top = request.dstrects[i].get_top();
    const float right = request.dstrects[i].get_right();
    const float bottom = request.dstrects[i].get_bottom();

    float uv_left = request.srcrects[i].get_left() / static_cast<float>(texture->get_texture_width());
    float uv_top = request.srcrects[i].get_top() / static_cast<float>(texture->get_texture_height());
    float uv_right = request.srcrects[i].get_right() / static_cast<float>(texture->get_texture_width());
    float uv_bottom = request.srcrects[i].get_bottom() / static_cast<float>(texture->get_texture_height());

    if (draw_req.flip & HORIZONTAL_FLIP)
      std::swap(uv_left, uv_right);
    if (draw_req.flip & VERTICAL_FLIP)
      std::swap(uv_top, uv_bottom);

    if (request.angles[i] == 0.0f)
    {
      push_quad(verts, left, top, right, bottom,
                uv_left, uv_top, uv_right, uv_bottom,
                request.color, draw_req.alpha);
    }
    else
    {
      const float center_x = (left + right) / 2.0f;
      const float center_y = (top + bottom) / 2.0f;
      const float sa = sinf(math::radians(request.angles[i]));
      const float ca = cosf(math::radians(request.angles[i]));
      const float corners[4][2] = {
        {left - center_x, top - center_y},
        {right - center_x, top - center_y},
        {right - center_x, bottom - center_y},
        {left - center_x, bottom - center_y},
      };
      const float uvs[4][2] = {
        {uv_left, uv_top}, {uv_right, uv_top},
        {uv_right, uv_bottom}, {uv_left, uv_bottom},
      };
      const int idx[6] = {0, 1, 2, 0, 2, 3};
      for (int k = 0; k < 6; ++k)
      {
        const float rx = corners[idx[k]][0] * ca - corners[idx[k]][1] * sa + center_x;
        const float ry = corners[idx[k]][0] * sa + corners[idx[k]][1] * ca + center_y;
        const float v[8] = {rx, ry, uvs[idx[k]][0], uvs[idx[k]][1],
                            request.color.red, request.color.green,
                            request.color.blue, request.color.alpha * draw_req.alpha};
        verts.insert(verts.end(), v, v + 8);
      }
    }
  }

  draw_vertices(draw_req.blend, false, texture, displacement,
                texture->get_sampler().get_animate(), 0,
                verts.data(), verts.size());
}

void
GPUPainter::draw_gradient(const DrawingRequest& draw_req)
{
  auto&& request = std::get<GradientRequest>(draw_req.request);
  const Rectf& region = request.region;

  const float l = region.get_left();
  const float t = region.get_top();
  const float r = region.get_right();
  const float b = region.get_bottom();

  Color c0, c1, c2, c3;
  if (request.direction == VERTICAL || request.direction == VERTICAL_SECTOR)
  {
    c0 = c1 = request.top;
    c2 = c3 = request.bottom;
  }
  else
  {
    c0 = c3 = request.top;
    c1 = c2 = request.bottom;
  }
  const Color* corners[4] = {&c0, &c1, &c2, &c3};
  const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  const float pos[4][2] = {{l, t}, {r, t}, {r, b}, {l, b}};

  std::vector<float> verts;
  verts.reserve(6 * 8);
  const int idx[6] = {0, 1, 2, 0, 2, 3};
  for (int k = 0; k < 6; ++k)
  {
    const float v[8] = {pos[idx[k]][0], pos[idx[k]][1], uv[idx[k]][0], uv[idx[k]][1],
                        corners[idx[k]]->red, corners[idx[k]]->green,
                        corners[idx[k]]->blue, corners[idx[k]]->alpha * draw_req.alpha};
    verts.insert(verts.end(), v, v + 8);
  }

  draw_vertices(draw_req.blend, false, m_video_system.white_texture(), nullptr,
                Vector(0.0f, 0.0f), 0, verts.data(), verts.size());
}

void
GPUPainter::draw_filled_rect(const DrawingRequest& draw_req)
{
  auto&& request = std::get<FillRectRequest>(draw_req.request);
  // Canvas already folded the context alpha into request.color.alpha;
  // GLPainter ignores draw_req.alpha here, so do the same (no double fade).
  const Rectf& rect = request.rect;

  if (request.radius == 0.0f)
  {
    std::vector<float> verts;
    verts.reserve(6 * 8);
    push_quad(verts, rect.get_left(), rect.get_top(), rect.get_right(), rect.get_bottom(),
              0.0f, 0.0f, 1.0f, 1.0f, request.color, 1.0f);
    draw_vertices(draw_req.blend, false, m_video_system.white_texture(), nullptr,
                  Vector(0.0f, 0.0f), request.blur, verts.data(), verts.size());
    return;
  }

  // Rounded rectangle, same outline as GLPainter: a triangle strip whose
  // rows run along the corner arcs (top arc, then bottom arc), expanded
  // here into a triangle list.
  const float radius = std::min(request.radius,
                                std::min(rect.get_width() / 2.0f, rect.get_height() / 2.0f));
  const float il = rect.get_left() + radius;
  const float it = rect.get_top() + radius;
  const float ir = rect.get_right() - radius;
  const float ib = rect.get_bottom() - radius;

  constexpr int n = 8;
  std::vector<Vector> strip;
  strip.reserve((n + 1) * 4);
  for (int i = 0; i <= n; ++i)
  {
    const float x = sinf(static_cast<float>(i) * math::PI_2 / static_cast<float>(n)) * radius;
    const float y = cosf(static_cast<float>(i) * math::PI_2 / static_cast<float>(n)) * radius;
    strip.emplace_back(il - x, it - y);
    strip.emplace_back(ir + x, it - y);
  }
  for (int i = 0; i <= n; ++i)
  {
    const float x = cosf(static_cast<float>(i) * math::PI_2 / static_cast<float>(n)) * radius;
    const float y = sinf(static_cast<float>(i) * math::PI_2 / static_cast<float>(n)) * radius;
    strip.emplace_back(il - x, ib + y);
    strip.emplace_back(ir + x, ib + y);
  }

  std::vector<float> verts;
  verts.reserve((strip.size() - 2) * 3 * 8);
  for (size_t i = 0; i + 2 < strip.size(); ++i)
  {
    // Alternate winding to keep strip order; culling is off anyway.
    if (i % 2 == 0)
      push_triangle(verts, strip[i], strip[i + 1], strip[i + 2], request.color, 1.0f);
    else
      push_triangle(verts, strip[i + 1], strip[i], strip[i + 2], request.color, 1.0f);
  }
  draw_vertices(draw_req.blend, false, m_video_system.white_texture(), nullptr,
                Vector(0.0f, 0.0f), request.blur, verts.data(), verts.size());
}

void
GPUPainter::push_triangle(std::vector<float>& out, const Vector& a, const Vector& b,
                          const Vector& c, const Color& color, float alpha)
{
  const float verts[3][8] = {
    {a.x, a.y, 0.0f, 0.0f, color.red, color.green, color.blue, color.alpha * alpha},
    {b.x, b.y, 0.0f, 0.0f, color.red, color.green, color.blue, color.alpha * alpha},
    {c.x, c.y, 0.0f, 0.0f, color.red, color.green, color.blue, color.alpha * alpha},
  };
  for (const auto& v : verts)
    out.insert(out.end(), v, v + 8);
}

void
GPUPainter::push_quad_wrapper(const DrawingRequest& draw_req, const Rectf& rect, const Color& color)
{
  std::vector<float> verts;
  verts.reserve(6 * 8);
  push_quad(verts, rect.get_left(), rect.get_top(), rect.get_right(), rect.get_bottom(),
            0.0f, 0.0f, 1.0f, 1.0f, color, draw_req.alpha);
  draw_vertices(draw_req.blend, false, m_video_system.white_texture(), nullptr,
                Vector(0.0f, 0.0f), 0, verts.data(), verts.size());
}

void
GPUPainter::draw_inverse_ellipse(const DrawingRequest& draw_req)
{
  // Same tessellation as GLPainter: the screen outside the ellipse is
  // covered by triangles fanning from the screen corners/edge midpoints
  // to the ellipse outline.
  auto&& request = std::get<InverseEllipseRequest>(draw_req.request);

  const float x = request.pos.x;
  const float y = request.pos.y;
  const float w = request.size.x / 2.0f;
  const float h = request.size.y / 2.0f;

  const Size screen = m_video_system.get_viewport().get_screen_size();
  const float sw = static_cast<float>(screen.width);
  const float sh = static_cast<float>(screen.height);

  constexpr int slices = 16;
  std::vector<float> verts;
  verts.reserve((4 + 4 * slices) * 3 * 8);
  auto tri = [&](Vector a, Vector b, Vector c) {
    push_triangle(verts, a, b, c, request.color, 1.0f);
  };

  // Bottom, top, left, right.
  tri(Vector(sw, sh), Vector(0, sh), Vector(x, y + h));
  tri(Vector(sw, 0), Vector(0, 0), Vector(x, y - h));
  tri(Vector(sw, 0), Vector(sw, sh), Vector(x + w, y));
  tri(Vector(0, 0), Vector(0, sh), Vector(x - w, y));

  for (int i = 0; i < slices; ++i)
  {
    const float a1 = math::PI_2 / static_cast<float>(slices) * static_cast<float>(i);
    const float a2 = math::PI_2 / static_cast<float>(slices) * static_cast<float>(i + 1);
    const float ex1 = sinf(a1) * w, ey1 = cosf(a1) * h;
    const float ex2 = sinf(a2) * w, ey2 = cosf(a2) * h;

    tri(Vector(sw, sh), Vector(x + ex1, y + ey1), Vector(x + ex2, y + ey2));
    tri(Vector(0, 0),   Vector(x - ex1, y - ey1), Vector(x - ex2, y - ey2));
    tri(Vector(sw, 0),  Vector(x + ex1, y - ey1), Vector(x + ex2, y - ey2));
    tri(Vector(0, sh),  Vector(x - ex1, y + ey1), Vector(x - ex2, y + ey2));
  }

  draw_vertices(draw_req.blend, false, m_video_system.white_texture(), nullptr,
                Vector(0.0f, 0.0f), 0, verts.data(), verts.size());
}

void
GPUPainter::get_pixel(const DrawingRequest& draw_req) const
{
  // Lightmap texel under the requested logical position (like GLPainter's
  // glReadPixels, but queued: the color arrives a frame or two later).
  auto&& request = std::get<GetPixelRequest>(draw_req.request);
  if (!m_video_system.lightmap_pass_open())
    return;

  const Size logical = m_video_system.get_viewport().get_screen_size();
  if (logical.width <= 0 || logical.height <= 0)
    return;
  const int x = static_cast<int>(request.pos.x *
    static_cast<float>(m_video_system.active_target_width()) / static_cast<float>(logical.width));
  const int y = static_cast<int>(request.pos.y *
    static_cast<float>(m_video_system.active_target_height()) / static_cast<float>(logical.height));
  m_video_system.request_lightmap_pixel(x, y, request.color_ptr);
}

void
GPUPainter::draw_line(const DrawingRequest& draw_req)
{
  // Canvas folds the context alpha into request.color.alpha (as for
  // rects, ellipses and triangles); draw_req.alpha must not apply again.
  auto&& request = std::get<LineRequest>(draw_req.request);
  const float v[16] = {
    request.pos.x, request.pos.y, 0.0f, 0.0f,
    request.color.red, request.color.green, request.color.blue, request.color.alpha,
    request.dest_pos.x, request.dest_pos.y, 0.0f, 0.0f,
    request.color.red, request.color.green, request.color.blue, request.color.alpha,
  };
  draw_vertices(draw_req.blend, true, m_video_system.white_texture(), nullptr,
                Vector(0.0f, 0.0f), 0, v, 16);
}

void
GPUPainter::draw_triangle(const DrawingRequest& draw_req)
{
  auto&& request = std::get<TriangleRequest>(draw_req.request);
  const float v[24] = {
    request.pos1.x, request.pos1.y, 0.0f, 0.0f,
    request.color.red, request.color.green, request.color.blue, request.color.alpha,
    request.pos2.x, request.pos2.y, 0.0f, 0.0f,
    request.color.red, request.color.green, request.color.blue, request.color.alpha,
    request.pos3.x, request.pos3.y, 0.0f, 0.0f,
    request.color.red, request.color.green, request.color.blue, request.color.alpha,
  };
  draw_vertices(draw_req.blend, false, m_video_system.white_texture(), nullptr,
                Vector(0.0f, 0.0f), 0, v, 24);
}
