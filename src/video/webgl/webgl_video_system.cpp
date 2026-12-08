//  SuperTux
//  Copyright (C) 2026 SuperTux-HD contributors
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.

#include "video/webgl/webgl_video_system.hpp"

#include <emscripten.h>
#include <emscripten/html5.h>
#include <emscripten/html5_webgl.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "math/util.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "util/log.hpp"
#include "video/drawing_request.hpp"
#include "video/color_transform.hpp"
#include "video/flip.hpp"
#include "video/fsr.hpp"
#include "video/gradient.hpp"
#include "video/sdl_surface.hpp"
#include "video/texture_manager.hpp"

namespace {

const char* VERTEX_SHADER = R"glsl(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
uniform vec2 u_target_size;
uniform vec4 u_viewport;
uniform vec2 u_logical_size;
uniform float u_y_sign; // 1: window (row 0 on top), -1: offscreen target (row 0 first)
out vec2 v_uv;
out vec4 v_color;
void main()
{
  vec2 physical = u_viewport.xy + a_position * (u_viewport.zw / u_logical_size);
  vec2 ndc = vec2(2.0 * physical.x / u_target_size.x - 1.0,
                  u_y_sign * (1.0 - 2.0 * physical.y / u_target_size.y));
  gl_Position = vec4(ndc, 0.0, 1.0);
  v_uv = a_uv;
  v_color = a_color;
}
)glsl";

const char* FRAGMENT_SHADER = R"glsl(#version 300 es
precision highp float;
in vec2 v_uv;
in vec4 v_color;
uniform sampler2D u_texture;
uniform sampler2D u_backdrop;
uniform vec2 u_target_size;
uniform vec2 u_animate;
uniform float u_game_time;
uniform int u_blur;
out vec4 frag_color;
void main()
{
  vec4 color = v_color * texture(u_texture, v_uv + u_animate * u_game_time);
  if (u_blur != 0)
  {
    // Box blur of the scene drawn so far (copied from the window, whose
    // fragment coordinates and texture rows both start at the bottom).
    vec2 uv = gl_FragCoord.xy / u_target_size;
    vec2 texel = 1.0 / u_target_size;
    vec4 sum = vec4(0.0);
    float num = 0.0;
    for (int y = -u_blur; y <= u_blur; ++y)
    {
      for (int x = -u_blur; x <= u_blur; ++x)
      {
        sum += texture(u_backdrop, uv + vec2(float(x), float(y)) * texel);
        num += 1.0;
      }
    }
    frag_color = vec4(mix(color.rgb, (sum / num).rgb * 1.05, color.a), 1.0);
  }
  else
  {
    frag_color = color;
  }
}
)glsl";


// Colorblind correction, run over the finished frame (see
// WebGLVideoSystem::run_color_transform). Same math as the RCAS pass in
// data/shader/gpu_fsr_rcas.frag: linear-light 3x3 matrix.
const char* POST_VERTEX_SHADER = R"glsl(#version 300 es
precision highp float;
void main()
{
  // Fullscreen triangle from gl_VertexID, no vertex buffer.
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)glsl";

const char* POST_FRAGMENT_SHADER = R"glsl(#version 300 es
precision highp float;
uniform sampler2D u_source;
uniform vec3 u_row0;
uniform vec3 u_row1;
uniform vec3 u_row2;
out vec4 frag_color;

vec3 srgb_to_linear(vec3 c)
{
  bvec3 lo = lessThanEqual(c, vec3(0.04045));
  return mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, lo);
}

vec3 linear_to_srgb(vec3 c)
{
  bvec3 lo = lessThanEqual(c, vec3(0.0031308));
  return mix(1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, c * 12.92, lo);
}

void main()
{
  vec3 c = texelFetch(u_source, ivec2(gl_FragCoord.xy), 0).rgb;
  vec3 lin = srgb_to_linear(clamp(c, vec3(0.0), vec3(1.0)));
  vec3 out_lin = vec3(dot(u_row0, lin), dot(u_row1, lin), dot(u_row2, lin));
  frag_color = vec4(linear_to_srgb(clamp(out_lin, vec3(0.0), vec3(1.0))), 1.0);
}
)glsl";


// ---------------------------------------------------------------------------
// FSR 1.0 for WebGL 2 (GLSL ES 3.00): EASU upscale and RCAS sharpen.
//
// Ported from AMD FidelityFX Super Resolution 1.0 (data/shader/ffx_fsr1.h,
// the same source the SDL_GPU/WebGPU shaders gpu_fsr_easu.frag and
// gpu_fsr_rcas.frag are built from), 32-bit path. Two changes for WebGL 2:
// there is no textureGather, so the twelve EASU taps are fetched with
// texelFetch at the texels a gather would have returned (clamped to the
// edge like the original sampler), and the constants FsrEasuCon computes on
// the CPU are derived in the shader from the two sizes.
//
// FidelityFX Super Resolution Sample
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and / or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// ---------------------------------------------------------------------------
const char* EASU_FRAGMENT_SHADER = R"glsl(#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
uniform sampler2D u_source;
uniform vec2 u_in_size;  // reduced-resolution scene, pixels
uniform vec2 u_out_size; // window, pixels
out vec4 frag_color;

vec3 tap(ivec2 p)
{
  return texelFetch(u_source, clamp(p, ivec2(0), ivec2(u_in_size) - ivec2(1)), 0).rgb;
}
float luma2(vec3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }
float rcp_lo(float a) { return uintBitsToFloat(0x7ef07ebbu - floatBitsToUint(a)); }
float rsq_lo(float a) { return uintBitsToFloat(0x5f347d74u - (floatBitsToUint(a) >> 1u)); }

// Filtering for a given tap: accumulate color (with negative lobe) and weight.
void easu_tap(inout vec3 aC, inout float aW, vec2 off, vec2 dir, vec2 len,
              float lob, float clp, vec3 c)
{
  vec2 v = vec2(off.x * dir.x + off.y * dir.y, off.x * -dir.y + off.y * dir.x);
  v *= len;
  float d2 = min(v.x * v.x + v.y * v.y, clp);
  // Approximation of lanczos2 without sin() or rcp(), or sqrt() to get x.
  float wB = 2.0 / 5.0 * d2 - 1.0;
  float wA = lob * d2 - 1.0;
  wB *= wB;
  wA *= wA;
  wB = 25.0 / 16.0 * wB - (25.0 / 16.0 - 1.0);
  float w = wB * wA;
  aC += c * w;
  aW += w;
}

// Accumulate direction and length for one of the four bilinear quadrants.
void easu_set(inout vec2 dir, inout float len, vec2 pp,
              bool biS, bool biT, bool biU, bool biV,
              float lA, float lB, float lC, float lD, float lE)
{
  float w = 0.0;
  if (biS) w = (1.0 - pp.x) * (1.0 - pp.y);
  if (biT) w = pp.x * (1.0 - pp.y);
  if (biU) w = (1.0 - pp.x) * pp.y;
  if (biV) w = pp.x * pp.y;
  float lenX = rcp_lo(max(abs(lD - lC), abs(lC - lB)));
  float dirX = lD - lB;
  dir.x += dirX * w;
  lenX = clamp(abs(dirX) * lenX, 0.0, 1.0);
  lenX *= lenX;
  len += lenX * w;
  float lenY = rcp_lo(max(abs(lE - lC), abs(lC - lA)));
  float dirY = lE - lA;
  dir.y += dirY * w;
  lenY = clamp(abs(dirY) * lenY, 0.0, 1.0);
  lenY *= lenY;
  len += lenY * w;
}

void main()
{
  vec2 ip = floor(gl_FragCoord.xy);
  // Output integer position to a pixel position in the input.
  vec2 ratio = u_in_size / u_out_size;
  vec2 pp = ip * ratio + (0.5 * ratio - 0.5);
  vec2 fp_f = floor(pp);
  pp -= fp_f;
  ivec2 fp = ivec2(fp_f);

  // 12-tap kernel around 'f'.
  //    b c
  //  e f g h
  //  i j k l
  //    n o
  vec3 b = tap(fp + ivec2(0, -1));
  vec3 c = tap(fp + ivec2(1, -1));
  vec3 e = tap(fp + ivec2(-1, 0));
  vec3 f = tap(fp);
  vec3 g = tap(fp + ivec2(1, 0));
  vec3 h = tap(fp + ivec2(2, 0));
  vec3 i = tap(fp + ivec2(-1, 1));
  vec3 j = tap(fp + ivec2(0, 1));
  vec3 k = tap(fp + ivec2(1, 1));
  vec3 l = tap(fp + ivec2(2, 1));
  vec3 n = tap(fp + ivec2(0, 2));
  vec3 o = tap(fp + ivec2(1, 2));

  // Simplest multi-channel approximate luma possible (luma times 2).
  float bL = luma2(b), cL = luma2(c), eL = luma2(e), fL = luma2(f);
  float gL = luma2(g), hL = luma2(h), iL = luma2(i), jL = luma2(j);
  float kL = luma2(k), lL = luma2(l), nL = luma2(n), oL = luma2(o);

  // Accumulate for bilinear interpolation.
  vec2 dir = vec2(0.0);
  float len = 0.0;
  easu_set(dir, len, pp, true, false, false, false, bL, eL, fL, gL, jL);
  easu_set(dir, len, pp, false, true, false, false, cL, fL, gL, hL, kL);
  easu_set(dir, len, pp, false, false, true, false, fL, iL, jL, kL, nL);
  easu_set(dir, len, pp, false, false, false, true, gL, jL, kL, lL, oL);

  // Normalize with approximation, and cleanup close to zero.
  vec2 dir2 = dir * dir;
  float dirR = dir2.x + dir2.y;
  bool zro = dirR < (1.0 / 32768.0);
  dirR = rsq_lo(dirR);
  dirR = zro ? 1.0 : dirR;
  dir.x = zro ? 1.0 : dir.x;
  dir *= vec2(dirR);
  // Transform from {0 to 2} to {0 to 1} range, and shape with square.
  len = len * 0.5;
  len *= len;
  // Stretch kernel {1.0 vert|horz, to sqrt(2.0) on diagonal}.
  float stretch = (dir.x * dir.x + dir.y * dir.y) * rcp_lo(max(abs(dir.x), abs(dir.y)));
  // Anisotropic length after rotation.
  vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 + -0.5 * len);
  // Based on the amount of 'edge', the window shifts.
  float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
  // Set distance^2 clipping point to the end of the adjustable window.
  float clp = rcp_lo(lob);

  // Accumulation mixed with min/max of the 4 nearest.
  vec3 min4 = min(min(min(f, g), j), k);
  vec3 max4 = max(max(max(f, g), j), k);
  vec3 aC = vec3(0.0);
  float aW = 0.0;
  easu_tap(aC, aW, vec2( 0.0, -1.0) - pp, dir, len2, lob, clp, b);
  easu_tap(aC, aW, vec2( 1.0, -1.0) - pp, dir, len2, lob, clp, c);
  easu_tap(aC, aW, vec2(-1.0,  1.0) - pp, dir, len2, lob, clp, i);
  easu_tap(aC, aW, vec2( 0.0,  1.0) - pp, dir, len2, lob, clp, j);
  easu_tap(aC, aW, vec2( 0.0,  0.0) - pp, dir, len2, lob, clp, f);
  easu_tap(aC, aW, vec2(-1.0,  0.0) - pp, dir, len2, lob, clp, e);
  easu_tap(aC, aW, vec2( 1.0,  1.0) - pp, dir, len2, lob, clp, k);
  easu_tap(aC, aW, vec2( 2.0,  1.0) - pp, dir, len2, lob, clp, l);
  easu_tap(aC, aW, vec2( 2.0,  0.0) - pp, dir, len2, lob, clp, h);
  easu_tap(aC, aW, vec2( 1.0,  0.0) - pp, dir, len2, lob, clp, g);
  easu_tap(aC, aW, vec2( 1.0,  2.0) - pp, dir, len2, lob, clp, o);
  easu_tap(aC, aW, vec2( 0.0,  2.0) - pp, dir, len2, lob, clp, n);

  // Normalize and dering. The result may be negative or above 1.0 (the
  // target is half-float), RCAS needs the unclipped values.
  frag_color = vec4(min(max4, max(min4, aC * (1.0 / aW))), 1.0);
}
)glsl";

const char* RCAS_FRAGMENT_SHADER = R"glsl(#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
uniform sampler2D u_source;
uniform float u_sharpness; // exp2(-stops): 1.0 = maximum, smaller = less
uniform float u_enabled;   // 0: pass the source through (no sharpening)
out vec4 frag_color;

vec3 load(ivec2 p)
{
  return texelFetch(u_source, clamp(p, ivec2(0), textureSize(u_source, 0) - ivec2(1)), 0).rgb;
}
// Medium precision reciprocal approximation: avoids visible tonality changes.
float rcp_med(float a)
{
  float b = uintBitsToFloat(0x7ef19fffu - floatBitsToUint(a));
  return b * (-b * a + 2.0);
}
float min3(float x, float y, float z) { return min(x, min(y, z)); }
float max3(float x, float y, float z) { return max(x, max(y, z)); }

void main()
{
  ivec2 sp = ivec2(gl_FragCoord.xy);
  //    b
  //  d e f
  //    h
  vec3 e = load(sp);
  if (u_enabled < 0.5)
  {
    frag_color = vec4(e, 1.0);
    return;
  }
  vec3 b = load(sp + ivec2(0, -1));
  vec3 d = load(sp + ivec2(-1, 0));
  vec3 f = load(sp + ivec2(1, 0));
  vec3 h = load(sp + ivec2(0, 1));
  // Min and max of the ring.
  float mn4R = min(min3(b.r, d.r, f.r), h.r);
  float mn4G = min(min3(b.g, d.g, f.g), h.g);
  float mn4B = min(min3(b.b, d.b, f.b), h.b);
  float mx4R = max(max3(b.r, d.r, f.r), h.r);
  float mx4G = max(max3(b.g, d.g, f.g), h.g);
  float mx4B = max(max3(b.b, d.b, f.b), h.b);
  // Limiters. The reference divides by 4*mx4 and 4*mn4-4, which is 0/0 on
  // pure black and pure white neighborhoods; keep the denominators off zero
  // so those pixels pass through instead of turning into NaN.
  float hitMinR = min(mn4R, e.r) / max(4.0 * mx4R, 1e-6);
  float hitMinG = min(mn4G, e.g) / max(4.0 * mx4G, 1e-6);
  float hitMinB = min(mn4B, e.b) / max(4.0 * mx4B, 1e-6);
  float hitMaxR = (1.0 - max(mx4R, e.r)) / min(4.0 * mn4R - 4.0, -1e-6);
  float hitMaxG = (1.0 - max(mx4G, e.g)) / min(4.0 * mn4G - 4.0, -1e-6);
  float hitMaxB = (1.0 - max(mx4B, e.b)) / min(4.0 * mn4B - 4.0, -1e-6);
  float lobeR = max(-hitMinR, hitMaxR);
  float lobeG = max(-hitMinG, hitMaxG);
  float lobeB = max(-hitMinB, hitMaxB);
  // FSR_RCAS_LIMIT = 0.25 - 1/16
  float lobe = max(-(0.25 - (1.0 / 16.0)), min(max3(lobeR, lobeG, lobeB), 0.0)) * u_sharpness;
  float rcpL = rcp_med(4.0 * lobe + 1.0);
  vec3 pix = (lobe * b + lobe * d + lobe * h + lobe * f + e) * rcpL;
  frag_color = vec4(pix, 1.0);
}
)glsl";

GLuint
compile_shader(GLenum type, const char* source)
{
  const GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);

  GLint compiled = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (compiled == GL_TRUE)
    return shader;

  GLint length = 0;
  glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
  std::string message(static_cast<size_t>(std::max(1, length)), '\0');
  glGetShaderInfoLog(shader, length, nullptr, message.data());
  glDeleteShader(shader);
  throw std::runtime_error("WebGL shader compilation failed: " + message);
}

GLuint
create_program(const char* vertex_source = VERTEX_SHADER,
               const char* fragment_source = FRAGMENT_SHADER)
{
  const GLuint vertex = compile_shader(GL_VERTEX_SHADER, vertex_source);
  GLuint fragment = 0;
  try
  {
    fragment = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
  }
  catch (...)
  {
    glDeleteShader(vertex);
    throw;
  }

  const GLuint program = glCreateProgram();
  glAttachShader(program, vertex);
  glAttachShader(program, fragment);
  glLinkProgram(program);
  glDeleteShader(vertex);
  glDeleteShader(fragment);

  GLint linked = GL_FALSE;
  glGetProgramiv(program, GL_LINK_STATUS, &linked);
  if (linked == GL_TRUE)
    return program;

  GLint length = 0;
  glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
  std::string message(static_cast<size_t>(std::max(1, length)), '\0');
  glGetProgramInfoLog(program, length, nullptr, message.data());
  glDeleteProgram(program);
  throw std::runtime_error("WebGL shader linking failed: " + message);
}

GLenum
texture_wrap(GLenum value)
{
  switch (value)
  {
    case GL_REPEAT: return GL_REPEAT;
    case GL_MIRRORED_REPEAT: return GL_MIRRORED_REPEAT;
    default: return GL_CLAMP_TO_EDGE;
  }
}

const char*
gl_string(GLenum name)
{
  const GLubyte* value = glGetString(name);
  return value ? reinterpret_cast<const char*>(value) : "(unknown)";
}

// Copy the bound pixel-pack buffer into WASM memory. WebGL 2 has
// getBufferSubData but OpenGL ES 3.0 headers do not declare it.
EM_JS(int, supertux_get_pack_buffer, (int size, uint8_t* dst), {
  try {
    GLctx.getBufferSubData(GLctx.PIXEL_PACK_BUFFER, 0, HEAPU8, dst, size);
    return 1;
  } catch (e) {
    console.warn('[superTux] getBufferSubData failed:', e);
    return 0;
  }
});

inline float*
put_vertex(float* out, float x, float y, float u, float v,
           const Color& color, float alpha)
{
  out[0] = x;
  out[1] = y;
  out[2] = u;
  out[3] = v;
  out[4] = color.red;
  out[5] = color.green;
  out[6] = color.blue;
  out[7] = color.alpha * alpha;
  return out + 8;
}

// Two triangles, same vertex order as the SDL_GPU painter.
inline float*
put_quad(float* out, float left, float top, float right, float bottom,
         float uv_left, float uv_top, float uv_right, float uv_bottom,
         const Color& color, float alpha)
{
  out = put_vertex(out, left, top, uv_left, uv_top, color, alpha);
  out = put_vertex(out, right, top, uv_right, uv_top, color, alpha);
  out = put_vertex(out, right, bottom, uv_right, uv_bottom, color, alpha);
  out = put_vertex(out, left, bottom, uv_left, uv_bottom, color, alpha);
  out = put_vertex(out, left, top, uv_left, uv_top, color, alpha);
  out = put_vertex(out, right, bottom, uv_right, uv_bottom, color, alpha);
  return out;
}

inline float*
put_triangle(float* out, float ax, float ay, float bx, float by,
             float cx, float cy, const Color& color)
{
  out = put_vertex(out, ax, ay, 0.0f, 0.0f, color, 1.0f);
  out = put_vertex(out, bx, by, 0.0f, 0.0f, color, 1.0f);
  out = put_vertex(out, cx, cy, 0.0f, 0.0f, color, 1.0f);
  return out;
}

} // namespace

WebGLTexture::WebGLTexture(const SDL_Surface& image, const Sampler& sampler) :
  Texture(sampler),
  m_handle(0),
  m_framebuffer(0),
  m_width(0),
  m_height(0)
{
  upload(image);
}

WebGLTexture::WebGLTexture(int width, int height, bool half_float) :
  Texture(Sampler()),
  m_handle(0),
  m_framebuffer(0),
  m_width(std::max(1, width)),
  m_height(std::max(1, height))
{
  glGenTextures(1, &m_handle);
  glBindTexture(GL_TEXTURE_2D, m_handle);
  if (half_float)
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, m_width, m_height, 0,
                 GL_RGBA, GL_HALF_FLOAT, nullptr);
  else
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, m_width, m_height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  glGenFramebuffers(1, &m_framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         m_handle, 0);
  const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (status != GL_FRAMEBUFFER_COMPLETE)
  {
    glDeleteFramebuffers(1, &m_framebuffer);
    glDeleteTextures(1, &m_handle);
    m_framebuffer = 0;
    m_handle = 0;
    // The caller checks get_framebuffer() (a missing float render target is
    // expected on some browsers and handled there, so no warning for it).
    if (!half_float)
      log_warning << "WebGL lightmap framebuffer is incomplete (status 0x"
                  << std::hex << status << std::dec << ")" << std::endl;
  }
}

WebGLTexture::~WebGLTexture()
{
  if (m_framebuffer)
    glDeleteFramebuffers(1, &m_framebuffer);
  if (m_handle)
    glDeleteTextures(1, &m_handle);
}

void
WebGLTexture::reload(const SDL_Surface& image)
{
  upload(image);
}

void
WebGLTexture::upload(const SDL_Surface& image)
{
  SDL_Surface* converted = nullptr;
  const SDL_Surface* src = &image;
  if (image.format != SDL_PIXELFORMAT_RGBA32)
  {
    converted = SDL_ConvertSurface(const_cast<SDL_Surface*>(&image),
                                   SDL_PIXELFORMAT_RGBA32);
    if (!converted)
    {
      log_warning << "SDL_ConvertSurface failed for WebGL texture: "
                  << SDL_GetError() << std::endl;
      SDL_ClearError();
      return;
    }
    src = converted;
  }

  const int width = src->w;
  const int height = src->h;
  const int pitch = src->pitch;
  std::vector<Uint8> pixels(static_cast<size_t>(width) *
                            static_cast<size_t>(height) * 4);
  const Uint8* source_pixels = static_cast<const Uint8*>(src->pixels);
  const size_t row_bytes = static_cast<size_t>(width) * 4;
  for (int y = 0; y < height; ++y)
    std::memcpy(pixels.data() + static_cast<size_t>(y) * row_bytes,
                source_pixels + static_cast<size_t>(y) * pitch,
                row_bytes);

  if (converted)
    SDL_DestroySurface(converted);

  // Keep the handle across reloads so queued draws and caches stay valid.
  if (!m_handle)
    glGenTextures(1, &m_handle);
  glBindTexture(GL_TEXTURE_2D, m_handle);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
               GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

  const bool linear = m_sampler.get_filter() != GL_NEAREST;
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                  linear ? GL_LINEAR : GL_NEAREST);
  // Match GPUTexture's mip chain: it stops at the smaller dimension,
  // and the native sampler uses linear mip interpolation for both filters.
  const bool has_mipmaps = width > 1 && height > 1;
  const GLint max_mip_level = has_mipmaps ?
    static_cast<GLint>(std::floor(std::log2(static_cast<float>(std::min(width, height))))) : 0;
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, max_mip_level);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                  has_mipmaps ?
                    (linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR) :
                    (linear ? GL_LINEAR : GL_NEAREST));
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                  texture_wrap(m_sampler.get_wrap_s()));
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                  texture_wrap(m_sampler.get_wrap_t()));
  if (has_mipmaps)
    glGenerateMipmap(GL_TEXTURE_2D);

  m_width = width;
  m_height = height;
}

WebGLPainter::WebGLPainter(WebGLVideoSystem& video_system, bool is_screen) :
  m_video_system(video_system),
  m_is_screen(is_screen),
  m_clip_rect{0, 0, 0, 0},
  m_clip_enabled(false)
{
}

float*
WebGLPainter::begin_vertices(Blend blend, bool lines, const WebGLTexture* texture,
                             const Vector& animate, int blur, size_t vertex_count)
{
  if (!texture || !texture->get_handle() || vertex_count == 0)
    return nullptr;
  if (!m_video_system.is_recording(m_is_screen ? WebGLPass::SCREEN : WebGLPass::LIGHTMAP))
  {
    m_video_system.report_dropped_draw();
    return nullptr;
  }

  WebGLDrawState state;
  state.texture = texture->get_handle();
  state.blend = blend;
  state.lines = lines;
  // Blur samples the screen drawn so far; there is none in the lightmap.
  state.blur_radius = m_is_screen ? blur : 0;
  state.clip_enabled = m_clip_enabled;
  state.clip_rect = m_clip_rect;
  state.animate_x = animate.x;
  state.animate_y = animate.y;
  return m_video_system.record_draw(state, vertex_count);
}

void
WebGLPainter::clear(const Color& color)
{
  if (m_is_screen)
  {
    // The screen is cleared when the pass is replayed.
    m_video_system.clear_color() = color;
    return;
  }
  // The lightmap painter must not touch the screen's clear color (that
  // turned the whole screen ambient-dark); it resets the lightmap instead.
  m_video_system.record_lightmap_clear(color);
}

void
WebGLPainter::set_clip_rect(const Rect& rect)
{
  m_clip_rect = rect.to_sdl();
  m_clip_enabled = true;
}

void
WebGLPainter::clear_clip_rect()
{
  m_clip_enabled = false;
}

void
WebGLPainter::get_pixel(const DrawingRequest& draw_req) const
{
  // Lightmap texel under the requested logical position; the color arrives
  // a frame or two later (MagicBlock polls it every frame).
  const auto& request = std::get<GetPixelRequest>(draw_req.request);
  if (!m_is_screen)
    m_video_system.request_lightmap_pixel(request.pos, request.color_ptr);
}

void
WebGLPainter::draw_texture(const DrawingRequest& draw_req)
{
  const auto& request = std::get<TextureRequest>(draw_req.request);
  if (!request.texture ||
      request.srcrects.size() != request.dstrects.size() ||
      request.srcrects.size() != request.angles.size() ||
      request.srcrects.empty())
    return;

  const auto* texture = static_cast<const WebGLTexture*>(request.texture);
  float* out = begin_vertices(draw_req.blend, false, texture,
                              texture->get_sampler().get_animate(), 0,
                              request.srcrects.size() * 6);
  if (!out)
    return;

  const float inv_width = 1.0f / static_cast<float>(texture->get_texture_width());
  const float inv_height = 1.0f / static_cast<float>(texture->get_texture_height());
  for (size_t i = 0; i < request.srcrects.size(); ++i)
  {
    const float left = request.dstrects[i].get_left();
    const float top = request.dstrects[i].get_top();
    const float right = request.dstrects[i].get_right();
    const float bottom = request.dstrects[i].get_bottom();
    float uv_left = request.srcrects[i].get_left() * inv_width;
    float uv_top = request.srcrects[i].get_top() * inv_height;
    float uv_right = request.srcrects[i].get_right() * inv_width;
    float uv_bottom = request.srcrects[i].get_bottom() * inv_height;

    if (draw_req.flip & HORIZONTAL_FLIP)
      std::swap(uv_left, uv_right);
    if (draw_req.flip & VERTICAL_FLIP)
      std::swap(uv_top, uv_bottom);

    if (request.angles[i] == 0.0f)
    {
      out = put_quad(out, left, top, right, bottom, uv_left, uv_top,
                     uv_right, uv_bottom, request.color, draw_req.alpha);
    }
    else
    {
      const float center_x = (left + right) / 2.0f;
      const float center_y = (top + bottom) / 2.0f;
      const float sine = std::sin(math::radians(request.angles[i]));
      const float cosine = std::cos(math::radians(request.angles[i]));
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
      const int indices[6] = {0, 1, 2, 0, 2, 3};
      for (int index : indices)
      {
        const float x = corners[index][0] * cosine -
                        corners[index][1] * sine + center_x;
        const float y = corners[index][0] * sine +
                        corners[index][1] * cosine + center_y;
        out = put_vertex(out, x, y, uvs[index][0], uvs[index][1],
                         request.color, draw_req.alpha);
      }
    }
  }
}

void
WebGLPainter::draw_gradient(const DrawingRequest& draw_req)
{
  const auto& request = std::get<GradientRequest>(draw_req.request);
  float* out = begin_vertices(draw_req.blend, false, m_video_system.white_texture(),
                              Vector(0.0f, 0.0f), 0, 6);
  if (!out)
    return;

  const Rectf& region = request.region;
  const float left = region.get_left();
  const float top = region.get_top();
  const float right = region.get_right();
  const float bottom = region.get_bottom();

  Color colors[4];
  if (request.direction == VERTICAL || request.direction == VERTICAL_SECTOR)
  {
    colors[0] = colors[1] = request.top;
    colors[2] = colors[3] = request.bottom;
  }
  else
  {
    colors[0] = colors[3] = request.top;
    colors[1] = colors[2] = request.bottom;
  }

  const float positions[4][2] = {
    {left, top}, {right, top}, {right, bottom}, {left, bottom}
  };
  const int indices[6] = {0, 1, 2, 0, 2, 3};
  for (int index : indices)
  {
    out = put_vertex(out, positions[index][0], positions[index][1],
                     index == 1 || index == 2 ? 1.0f : 0.0f,
                     index >= 2 ? 1.0f : 0.0f,
                     colors[index], draw_req.alpha);
  }
}

void
WebGLPainter::draw_filled_rect(const DrawingRequest& draw_req)
{
  // Canvas already folded the context alpha into request.color.alpha, so
  // draw_req.alpha must not apply again (same rule as the SDL_GPU painter).
  const auto& request = std::get<FillRectRequest>(draw_req.request);
  const Rectf& rect = request.rect;

  if (request.radius == 0.0f)
  {
    float* out = begin_vertices(draw_req.blend, false, m_video_system.white_texture(),
                                Vector(0.0f, 0.0f), request.blur, 6);
    if (out)
      put_quad(out, rect.get_left(), rect.get_top(), rect.get_right(),
               rect.get_bottom(), 0.0f, 0.0f, 1.0f, 1.0f, request.color, 1.0f);
    return;
  }

  // Rounded rectangle: a triangle strip whose rows run along the corner
  // arcs (top arc, then bottom arc), expanded into a triangle list.
  constexpr int n = 8;
  constexpr int strip_size = (n + 1) * 4;
  float* out = begin_vertices(draw_req.blend, false, m_video_system.white_texture(),
                              Vector(0.0f, 0.0f), request.blur,
                              (strip_size - 2) * 3);
  if (!out)
    return;

  const float radius = std::min(request.radius,
                                std::min(rect.get_width() / 2.0f, rect.get_height() / 2.0f));
  const float il = rect.get_left() + radius;
  const float it = rect.get_top() + radius;
  const float ir = rect.get_right() - radius;
  const float ib = rect.get_bottom() - radius;

  float sx[strip_size];
  float sy[strip_size];
  int count = 0;
  for (int i = 0; i <= n; ++i)
  {
    const float x = std::sin(static_cast<float>(i) * math::PI_2 / static_cast<float>(n)) * radius;
    const float y = std::cos(static_cast<float>(i) * math::PI_2 / static_cast<float>(n)) * radius;
    sx[count] = il - x; sy[count++] = it - y;
    sx[count] = ir + x; sy[count++] = it - y;
  }
  for (int i = 0; i <= n; ++i)
  {
    const float x = std::cos(static_cast<float>(i) * math::PI_2 / static_cast<float>(n)) * radius;
    const float y = std::sin(static_cast<float>(i) * math::PI_2 / static_cast<float>(n)) * radius;
    sx[count] = il - x; sy[count++] = ib + y;
    sx[count] = ir + x; sy[count++] = ib + y;
  }

  for (int i = 0; i + 2 < strip_size; ++i)
  {
    // Alternate winding to keep strip order; culling is off anyway.
    const int a = (i % 2 == 0) ? i : i + 1;
    const int b = (i % 2 == 0) ? i + 1 : i;
    out = put_triangle(out, sx[a], sy[a], sx[b], sy[b], sx[i + 2], sy[i + 2],
                       request.color);
  }
}

void
WebGLPainter::draw_inverse_ellipse(const DrawingRequest& draw_req)
{
  // The screen outside the ellipse is covered by triangles fanning from
  // the screen corners and edge midpoints to the ellipse outline.
  const auto& request = std::get<InverseEllipseRequest>(draw_req.request);

  constexpr int slices = 16;
  float* out = begin_vertices(draw_req.blend, false, m_video_system.white_texture(),
                              Vector(0.0f, 0.0f), 0, (4 + 4 * slices) * 3);
  if (!out)
    return;

  const float x = request.pos.x;
  const float y = request.pos.y;
  const float w = request.size.x / 2.0f;
  const float h = request.size.y / 2.0f;

  const Size screen = m_video_system.pass_logical_size();
  const float sw = static_cast<float>(screen.width);
  const float sh = static_cast<float>(screen.height);
  const Color& c = request.color;

  // Bottom, top, left, right.
  out = put_triangle(out, sw, sh, 0, sh, x, y + h, c);
  out = put_triangle(out, sw, 0, 0, 0, x, y - h, c);
  out = put_triangle(out, sw, 0, sw, sh, x + w, y, c);
  out = put_triangle(out, 0, 0, 0, sh, x - w, y, c);

  for (int i = 0; i < slices; ++i)
  {
    const float a1 = math::PI_2 / static_cast<float>(slices) * static_cast<float>(i);
    const float a2 = math::PI_2 / static_cast<float>(slices) * static_cast<float>(i + 1);
    const float ex1 = std::sin(a1) * w, ey1 = std::cos(a1) * h;
    const float ex2 = std::sin(a2) * w, ey2 = std::cos(a2) * h;

    out = put_triangle(out, sw, sh, x + ex1, y + ey1, x + ex2, y + ey2, c);
    out = put_triangle(out, 0, 0, x - ex1, y - ey1, x - ex2, y - ey2, c);
    out = put_triangle(out, sw, 0, x + ex1, y - ey1, x + ex2, y - ey2, c);
    out = put_triangle(out, 0, sh, x - ex1, y + ey1, x - ex2, y + ey2, c);
  }
}

void
WebGLPainter::draw_line(const DrawingRequest& draw_req)
{
  // Context alpha is already part of request.color (see draw_filled_rect).
  const auto& request = std::get<LineRequest>(draw_req.request);
  float* out = begin_vertices(draw_req.blend, true, m_video_system.white_texture(),
                              Vector(0.0f, 0.0f), 0, 2);
  if (!out)
    return;
  out = put_vertex(out, request.pos.x, request.pos.y, 0.0f, 0.0f, request.color, 1.0f);
  put_vertex(out, request.dest_pos.x, request.dest_pos.y, 0.0f, 0.0f, request.color, 1.0f);
}

void
WebGLPainter::draw_triangle(const DrawingRequest& draw_req)
{
  const auto& request = std::get<TriangleRequest>(draw_req.request);
  float* out = begin_vertices(draw_req.blend, false, m_video_system.white_texture(),
                              Vector(0.0f, 0.0f), 0, 3);
  if (out)
    put_triangle(out, request.pos1.x, request.pos1.y, request.pos2.x,
                 request.pos2.y, request.pos3.x, request.pos3.y, request.color);
}

WebGLRenderer::WebGLRenderer(WebGLVideoSystem& video_system, bool is_screen) :
  m_video_system(video_system),
  m_is_screen(is_screen),
  m_painter(new WebGLPainter(video_system, is_screen)),
  m_texture(),
  m_texture_logical_size(0, 0)
{
}

void
WebGLRenderer::ensure_target()
{
  const Size logical = m_video_system.get_viewport().get_screen_size();
  if (m_texture && logical == m_texture_logical_size)
    return;

  m_texture.reset(new WebGLTexture(std::max(1, logical.width / LIGHTMAP_DIV),
                                   std::max(1, logical.height / LIGHTMAP_DIV)));
  m_texture_logical_size = logical;
}

void
WebGLRenderer::start_draw()
{
  if (m_is_screen)
  {
    m_video_system.begin_pass(WebGLPass::SCREEN, nullptr);
  }
  else
  {
    ensure_target();
    m_video_system.begin_pass(WebGLPass::LIGHTMAP,
                              static_cast<WebGLTexture*>(m_texture.get()));
  }
}

void
WebGLRenderer::end_draw()
{
  m_video_system.end_pass(m_is_screen ? WebGLPass::SCREEN : WebGLPass::LIGHTMAP);
}

Painter&
WebGLRenderer::get_painter()
{
  return *m_painter;
}

Rect
WebGLRenderer::get_rect() const
{
  if (!m_is_screen && m_texture)
    return Rect(0, 0, m_texture->get_image_width(), m_texture->get_image_height());
  return m_video_system.get_viewport().get_rect();
}

Size
WebGLRenderer::get_logical_size() const
{
  return m_video_system.get_viewport().get_screen_size();
}

WebGLVideoSystem::WebGLVideoSystem() :
  m_context(nullptr),
  m_program(0),
  m_post_program(0),
  m_post_vao(0),
  m_post_failed(false),
  m_fsr_prepared(false),
  m_fsr_ready(false),
  m_fsr_half_float(false),
  m_easu_program(0),
  m_rcas_program(0),
  m_easu_source_uniform(-1),
  m_easu_in_size_uniform(-1),
  m_easu_out_size_uniform(-1),
  m_rcas_source_uniform(-1),
  m_rcas_sharp_uniform(-1),
  m_rcas_enabled_uniform(-1),
  m_fsr_scene(),
  m_fsr_mid(),
  m_fsr_scene_width(0),
  m_fsr_scene_height(0),
  m_split_frame(false),
  m_ui_phase(false),
  m_post_source_uniform(-1),
  m_post_rows_uniform{-1, -1, -1},
  m_vao(0),
  m_vbo(0),
  m_vbo_capacity(0),
  m_vbo_offset(0),
  m_target_size_uniform(-1),
  m_viewport_uniform(-1),
  m_logical_size_uniform(-1),
  m_y_sign_uniform(-1),
  m_texture_uniform(-1),
  m_backdrop_uniform(-1),
  m_animate_uniform(-1),
  m_game_time_uniform(-1),
  m_blur_uniform(-1),
  m_viewport(Rect(0, 0, 1920, 1080), Vector(1.0f, 1.0f)),
  m_texture_manager(),
  m_renderer(),
  m_lightmap(),
  m_white_texture(),
  m_clear_color(0.1f, 0.2f, 0.4f),
  m_vsync_mode(1),
  m_window_width(0),
  m_window_height(0),
  m_pass(WebGLPass::NONE),
  m_pass_target(nullptr),
  m_backdrop(0),
  m_backdrop_width(0),
  m_backdrop_height(0),
  m_backdrop_copied(false),
  m_readback_pbo(0),
  m_readback_fence(nullptr),
  m_readback_width(0),
  m_readback_height(0),
  m_screenshot_pending(false),
  m_dropped_draw_reported(false)
{
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

  create_sdl_window(SDL_WINDOW_OPENGL);
  m_context = SDL_GL_CreateContext(m_sdl_window.get());
  if (!m_context)
    throw std::runtime_error(std::string("Couldn't create WebGL 2 context: ") + SDL_GetError());

  // A constructor that throws never runs the destructor: release the
  // context and every GL object created so far ourselves.
  try
  {
    if (!SDL_GL_MakeCurrent(m_sdl_window.get(), m_context))
      throw std::runtime_error(std::string("Couldn't activate WebGL 2 context: ") + SDL_GetError());

    SDL_GetWindowSizeInPixels(m_sdl_window.get(), &m_window_width, &m_window_height);
    if (m_desktop_size.width <= 0 || m_desktop_size.height <= 0)
      m_desktop_size = Size(m_window_width, m_window_height);

    m_program = create_program();
    glGenVertexArrays(1, &m_vao);
    glBindVertexArray(m_vao);
    glGenBuffers(1, &m_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float),
                          reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float),
                          reinterpret_cast<void*>(4 * sizeof(float)));

    m_target_size_uniform = glGetUniformLocation(m_program, "u_target_size");
    m_viewport_uniform = glGetUniformLocation(m_program, "u_viewport");
    m_logical_size_uniform = glGetUniformLocation(m_program, "u_logical_size");
    m_y_sign_uniform = glGetUniformLocation(m_program, "u_y_sign");
    m_texture_uniform = glGetUniformLocation(m_program, "u_texture");
    m_backdrop_uniform = glGetUniformLocation(m_program, "u_backdrop");
    m_animate_uniform = glGetUniformLocation(m_program, "u_animate");
    m_game_time_uniform = glGetUniformLocation(m_program, "u_game_time");
    m_blur_uniform = glGetUniformLocation(m_program, "u_blur");

    // Sampler units never change: diffuse on 0, backdrop copy on 1.
    glUseProgram(m_program);
    glUniform1i(m_texture_uniform, 0);
    glUniform1i(m_backdrop_uniform, 1);

    // Colorblind post pass: compiled lazily on first use (see run_color_transform).
    glGenVertexArrays(1, &m_post_vao);
    glBindVertexArray(m_vao);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBlendEquation(GL_FUNC_ADD);
    log_info << "WebGL renderer: " << gl_string(GL_VERSION)
             << " / " << gl_string(GL_RENDERER) << std::endl;

    m_texture_manager.reset(new TextureManager);
    m_renderer.reset(new WebGLRenderer(*this, true));
    m_lightmap.reset(new WebGLRenderer(*this, false));

    SDLSurfacePtr white = SDLSurface::create_rgba(1, 1);
    std::memset(white->pixels, 0xFF, 4);
    m_white_texture = TexturePtr(new WebGLTexture(*white, Sampler()));

    apply_config();
  }
  catch (...)
  {
    shutdown();
    throw;
  }
}

WebGLVideoSystem::~WebGLVideoSystem()
{
  shutdown();
}

void
WebGLVideoSystem::shutdown()
{
  if (!m_context)
    return;

  if (m_sdl_window)
    SDL_GL_MakeCurrent(m_sdl_window.get(), m_context);

  release_readback();
  m_fsr_scene.reset();
  m_fsr_mid.reset();
  m_texture_manager.reset();
  m_renderer.reset();
  m_lightmap.reset();
  m_white_texture.reset();

  if (m_readback_pbo)
    glDeleteBuffers(1, &m_readback_pbo);
  if (m_backdrop)
    glDeleteTextures(1, &m_backdrop);
  if (m_vbo)
    glDeleteBuffers(1, &m_vbo);
  if (m_vao)
    glDeleteVertexArrays(1, &m_vao);
  if (m_program)
    glDeleteProgram(m_program);
  if (m_post_program)
    glDeleteProgram(m_post_program);
  if (m_easu_program)
    glDeleteProgram(m_easu_program);
  if (m_rcas_program)
    glDeleteProgram(m_rcas_program);
  m_easu_program = 0;
  m_rcas_program = 0;
  if (m_post_vao)
    glDeleteVertexArrays(1, &m_post_vao);
  m_post_program = 0;
  m_post_vao = 0;
  m_readback_pbo = 0;
  m_backdrop = 0;
  m_vbo = 0;
  m_vao = 0;
  m_program = 0;

  SDL_GL_DestroyContext(m_context);
  m_context = nullptr;
}

Renderer&
WebGLVideoSystem::get_renderer() const
{
  return *m_renderer;
}

Renderer&
WebGLVideoSystem::get_lightmap() const
{
  return *m_lightmap;
}

TexturePtr
WebGLVideoSystem::new_texture(const SDL_Surface& image, const Sampler& sampler)
{
  return TexturePtr(new WebGLTexture(image, sampler));
}

void
WebGLVideoSystem::apply_config()
{
  apply_video_mode();

#ifndef __ANDROID__
  const Size target_size =
    (g_config->use_fullscreen && g_config->fullscreen_size != Size(0, 0)) ?
      g_config->fullscreen_size : g_config->window_size;
#else
  const Size target_size = m_desktop_size;
#endif
  m_viewport = Viewport::from_size(target_size, m_desktop_size);

  // WebGL 2 outputs SDR, so the saved use_hdr setting is left alone (it
  // still applies when the same profile runs on a native build) and ignored
  // here. fsr_mode and fsr_sharpness are honored: the FSR programs are built
  // the first time a mode other than Off is selected.
  if (g_config->fsr_mode != fsr::MODE_OFF)
    prepare_fsr();
  set_vsync(g_config->vsync);
}

void
WebGLVideoSystem::on_resize(int w, int h)
{
  SDLBaseVideoSystem::on_resize(w, h);
}

void
WebGLVideoSystem::set_vsync(int mode)
{
  m_vsync_mode = mode;
  if (m_context && !SDL_GL_SetSwapInterval(mode == 0 ? 0 : 1))
  {
    log_warning << "SDL_GL_SetSwapInterval failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
  }
}

void
WebGLVideoSystem::report_dropped_draw()
{
  if (m_dropped_draw_reported)
    return;
  m_dropped_draw_reported = true;
  log_warning << "WebGL draw dropped: its pass is not being recorded (draw "
                 "outside start_draw()/end_draw()). Further occurrences are "
                 "not logged." << std::endl;
}

void
WebGLVideoSystem::begin_pass(WebGLPass pass, WebGLTexture* lightmap_target)
{
  if (m_pass != WebGLPass::NONE)
    end_pass(m_pass);

  m_pass = pass;
  m_pass_target = lightmap_target;
  m_arena.clear();
  m_cmds.clear();
  if (pass == WebGLPass::SCREEN)
  {
    // The one window size query per frame; every draw and the screenshot
    // use this value.
    SDL_GetWindowSizeInPixels(m_sdl_window.get(), &m_window_width, &m_window_height);
    m_backdrop_copied = false;
    // FSR: this frame is a world phase (reduced scale, upscaled afterwards)
    // and a UI phase (native); decided once, with its targets, here. If a
    // target cannot be made the frame is drawn the old way in one pass.
    m_ui_phase = false;
    m_split_frame = ui_split_active() && ensure_fsr_targets();
  }
  else
  {
    m_pixel_requests.clear();
    poll_lightmap_readback();
  }
}

void
WebGLVideoSystem::end_pass(WebGLPass pass)
{
  if (m_pass != pass)
    return;
  flush_pass();
  m_pass = WebGLPass::NONE;
  m_pass_target = nullptr;
}

float*
WebGLVideoSystem::record_draw(const WebGLDrawState& state, size_t vertex_count)
{
  const size_t old_floats = m_arena.size();
  if (!m_cmds.empty() && !m_cmds.back().is_clear && m_cmds.back().state == state)
  {
    m_cmds.back().vertex_count += static_cast<Uint32>(vertex_count);
  }
  else
  {
    DrawCmd cmd;
    cmd.state = state;
    cmd.first_vertex = static_cast<Uint32>(old_floats / 8);
    cmd.vertex_count = static_cast<Uint32>(vertex_count);
    m_cmds.push_back(cmd);
  }
  m_arena.resize(old_floats + vertex_count * 8);
  return m_arena.data() + old_floats;
}

void
WebGLVideoSystem::record_lightmap_clear(const Color& color)
{
  if (m_pass != WebGLPass::LIGHTMAP)
  {
    report_dropped_draw();
    return;
  }
  DrawCmd cmd;
  cmd.is_clear = true;
  cmd.clear_color = color;
  m_cmds.push_back(cmd);
}

void
WebGLVideoSystem::request_lightmap_pixel(const Vector& pos,
                                         const std::shared_ptr<Color>& out)
{
  if (m_pass != WebGLPass::LIGHTMAP || !m_pass_target || !out)
    return;
  const Size logical = m_viewport.get_screen_size();
  if (logical.width <= 0 || logical.height <= 0)
    return;

  const int width = m_pass_target->get_texture_width();
  const int height = m_pass_target->get_texture_height();
  const int x = static_cast<int>(pos.x * static_cast<float>(width) /
                                 static_cast<float>(logical.width));
  const int y = static_cast<int>(pos.y * static_cast<float>(height) /
                                 static_cast<float>(logical.height));
  m_pixel_requests.push_back({std::clamp(x, 0, width - 1),
                              std::clamp(y, 0, height - 1), out});
}

void
WebGLVideoSystem::upload_arena(Uint32& base_vertex)
{
  const size_t bytes = m_arena.size() * sizeof(float);
  glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
  if (m_vbo_offset + bytes > m_vbo_capacity)
  {
    // Out of room: orphan the buffer (growing it if this pass alone is
    // larger) so the GPU can finish the old contents undisturbed.
    size_t capacity = std::max<size_t>(m_vbo_capacity, 1u << 20);
    while (capacity < bytes)
      capacity *= 2;
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity), nullptr,
                 GL_STREAM_DRAW);
    m_vbo_capacity = capacity;
    m_vbo_offset = 0;
  }
  glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(m_vbo_offset),
                  static_cast<GLsizeiptr>(bytes), m_arena.data());
  base_vertex = static_cast<Uint32>(m_vbo_offset / (8 * sizeof(float)));
  m_vbo_offset += bytes;
}

void
WebGLVideoSystem::flush_pass()
{
  const bool lightmap = (m_pass == WebGLPass::LIGHTMAP);
  // Split frame: the world pass renders into the reduced-size FSR scene
  // target; the UI pass then draws onto the window (the upscaled world) and
  // neither clears nor needs to run when nothing was drawn.
  const bool scene_pass = !lightmap && m_split_frame && !m_ui_phase;
  const bool ui_pass = !lightmap && m_split_frame && m_ui_phase;
  if (ui_pass && m_cmds.empty())
  {
    m_arena.clear();
    return;
  }
  if (lightmap && (!m_pass_target || !m_pass_target->get_framebuffer()))
  {
    m_cmds.clear();
    m_arena.clear();
    return;
  }

  const int target_width = lightmap ? m_pass_target->get_texture_width() :
                           scene_pass ? m_fsr_scene_width : m_window_width;
  const int target_height = lightmap ? m_pass_target->get_texture_height() :
                            scene_pass ? m_fsr_scene_height : m_window_height;
  const Size logical = m_viewport.get_screen_size();
  if (target_width <= 0 || target_height <= 0 || logical.width <= 0 || logical.height <= 0)
  {
    m_cmds.clear();
    m_arena.clear();
    return;
  }
  // The lightmap fills its whole target; the screen draws into the viewport
  // rectangle (letterboxing).
  // (The scene target is bottom-row-first like the window, so it takes the
  // window's y sign and scissor convention below, not the lightmap's.)
  const Rect viewport = lightmap ? Rect(0, 0, target_width, target_height) :
    scene_pass ? fsr::scale_rect(m_viewport.get_rect(),
                                 static_cast<float>(m_fsr_scene_width) / static_cast<float>(m_window_width))
               : m_viewport.get_rect();

  glBindFramebuffer(GL_FRAMEBUFFER, lightmap ? m_pass_target->get_framebuffer() :
                                    scene_pass ? m_fsr_scene->get_framebuffer() : 0);
  glViewport(0, 0, target_width, target_height);
  glDisable(GL_SCISSOR_TEST);
  if (!ui_pass)
  {
    if (lightmap)
      glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    else
      glClearColor(m_clear_color.red, m_clear_color.green, m_clear_color.blue,
                   m_clear_color.alpha);
    glClear(GL_COLOR_BUFFER_BIT);
  }

  if (!m_cmds.empty())
  {
    Uint32 base_vertex = 0;
    upload_arena(base_vertex);

    glUseProgram(m_program);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glUniform2f(m_target_size_uniform, static_cast<float>(target_width),
                static_cast<float>(target_height));
    glUniform4f(m_viewport_uniform, static_cast<float>(viewport.left),
                static_cast<float>(viewport.top),
                static_cast<float>(viewport.get_width()),
                static_cast<float>(viewport.get_height()));
    glUniform2f(m_logical_size_uniform, static_cast<float>(logical.width),
                static_cast<float>(logical.height));
    glUniform1f(m_y_sign_uniform, lightmap ? -1.0f : 1.0f);
    glUniform1f(m_game_time_uniform, g_game_time);
    glActiveTexture(GL_TEXTURE0);

    // Bound state, tracked to skip redundant calls within this pass.
    GLuint bound_texture = 0;
    int bound_blend = -1;
    float bound_ax = 0.0f;
    float bound_ay = 0.0f;
    glUniform2f(m_animate_uniform, 0.0f, 0.0f);
    int bound_blur = 0;
    glUniform1i(m_blur_uniform, 0);
    bool scissor_on = false;
    SDL_Rect bound_scissor{0, 0, -1, -1};

    for (const DrawCmd& cmd : m_cmds)
    {
      if (cmd.is_clear)
      {
        if (scissor_on)
        {
          glDisable(GL_SCISSOR_TEST);
          scissor_on = false;
        }
        glClearColor(cmd.clear_color.red, cmd.clear_color.green,
                     cmd.clear_color.blue, cmd.clear_color.alpha);
        glClear(GL_COLOR_BUFFER_BIT);
        continue;
      }

      const WebGLDrawState& state = cmd.state;

      int blur = 0;
      if (state.blur_radius != 0 && !lightmap)
      {
        // The first blurred fill snapshots the screen drawn so far; later
        // ones sample the same copy.
        if (!m_backdrop_copied)
        {
          ensure_backdrop(target_width, target_height);
          glActiveTexture(GL_TEXTURE1);
          glBindTexture(GL_TEXTURE_2D, m_backdrop);
          glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, target_width, target_height);
          glActiveTexture(GL_TEXTURE0);
          m_backdrop_copied = true;
        }
        blur = state.blur_radius;
      }
      if (blur != bound_blur)
      {
        glUniform1i(m_blur_uniform, blur);
        bound_blur = blur;
      }

      if (state.texture != bound_texture)
      {
        glBindTexture(GL_TEXTURE_2D, state.texture);
        bound_texture = state.texture;
      }
      if (state.animate_x != bound_ax || state.animate_y != bound_ay)
      {
        glUniform2f(m_animate_uniform, state.animate_x, state.animate_y);
        bound_ax = state.animate_x;
        bound_ay = state.animate_y;
      }

      const int blend_key = static_cast<int>(state.blend);
      if (blend_key != bound_blend)
      {
        switch (state.blend)
        {
          case Blend::NONE:
            glDisable(GL_BLEND);
            break;
          case Blend::BLEND:
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            break;
          case Blend::ADD:
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            break;
          case Blend::MOD:
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_DST_ALPHA, GL_ZERO);
            break;
        }
        bound_blend = blend_key;
      }

      if (state.clip_enabled)
      {
        // Clip rects arrive in logical pixels; map through the viewport.
        const SDL_Rect& clip = state.clip_rect;
        const int x = viewport.left + viewport.get_width() * clip.x / logical.width;
        const int y_top = viewport.top + viewport.get_height() * clip.y / logical.height;
        const int clip_width = viewport.get_width() * clip.w / logical.width;
        const int clip_height = viewport.get_height() * clip.h / logical.height;
        const int left = std::clamp(x, 0, target_width);
        const int top = std::clamp(y_top, 0, target_height);
        const int right = std::clamp(x + clip_width, 0, target_width);
        const int bottom = std::clamp(y_top + clip_height, 0, target_height);
        // GL scissor rows count from the bottom of the window; the lightmap
        // is stored top row first.
        const SDL_Rect scissor{left, lightmap ? top : target_height - bottom,
                               std::max(0, right - left), std::max(0, bottom - top)};
        if (!scissor_on)
        {
          glEnable(GL_SCISSOR_TEST);
          scissor_on = true;
          bound_scissor.w = -1;
        }
        if (scissor.x != bound_scissor.x || scissor.y != bound_scissor.y ||
            scissor.w != bound_scissor.w || scissor.h != bound_scissor.h)
        {
          glScissor(scissor.x, scissor.y, scissor.w, scissor.h);
          bound_scissor = scissor;
        }
      }
      else if (scissor_on)
      {
        glDisable(GL_SCISSOR_TEST);
        scissor_on = false;
      }

      glDrawArrays(state.lines ? GL_LINES : GL_TRIANGLES,
                   static_cast<GLint>(base_vertex + cmd.first_vertex),
                   static_cast<GLsizei>(cmd.vertex_count));
    }
    glDisable(GL_SCISSOR_TEST);
  }

  if (lightmap)
  {
    if (!m_pixel_requests.empty())
      queue_lightmap_readback(target_width, target_height);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
  }
  else if (scene_pass)
  {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
  }
  m_pixel_requests.clear();
  m_cmds.clear();
  m_arena.clear();
}

void
WebGLVideoSystem::ensure_backdrop(int width, int height)
{
  if (m_backdrop && m_backdrop_width == width && m_backdrop_height == height)
    return;
  if (!m_backdrop)
    glGenTextures(1, &m_backdrop);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, m_backdrop);
  // RGB: the window has no alpha channel, and a copy may only take
  // components the source has.
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB,
               GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glActiveTexture(GL_TEXTURE0);
  m_backdrop_width = width;
  m_backdrop_height = height;
}

void
WebGLVideoSystem::queue_lightmap_readback(int width, int height)
{
  // One read in flight. If the previous one has not completed, the new
  // requests are dropped; MagicBlock asks again next frame.
  if (m_readback_fence)
    return;

  if (!m_readback_pbo)
    glGenBuffers(1, &m_readback_pbo);
  glBindBuffer(GL_PIXEL_PACK_BUFFER, m_readback_pbo);
  glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<GLsizeiptr>(width) * height * 4,
               nullptr, GL_STREAM_READ);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  m_readback_fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  glFlush();
  m_readback_width = width;
  m_readback_height = height;
  m_readback_requests = std::move(m_pixel_requests);
  m_pixel_requests.clear();
}

void
WebGLVideoSystem::poll_lightmap_readback()
{
  if (!m_readback_fence)
    return;

  const GLenum status = glClientWaitSync(m_readback_fence, 0, 0);
  if (status == GL_TIMEOUT_EXPIRED)
    return; // not finished; look again next time

  bool ok = (status == GL_ALREADY_SIGNALED || status == GL_CONDITION_SATISFIED);
  if (ok)
  {
    const int size = m_readback_width * m_readback_height * 4;
    m_readback_pixels.resize(static_cast<size_t>(size));
    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_readback_pbo);
    ok = supertux_get_pack_buffer(size, m_readback_pixels.data()) != 0;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  }
  if (ok)
  {
    for (const PixelRequest& request : m_readback_requests)
    {
      const Uint8* px = m_readback_pixels.data() +
        (static_cast<size_t>(request.y) * m_readback_width + request.x) * 4;
      *request.out = Color(static_cast<float>(px[0]) / 255.0f,
                           static_cast<float>(px[1]) / 255.0f,
                           static_cast<float>(px[2]) / 255.0f);
    }
  }
  release_readback();
}

void
WebGLVideoSystem::release_readback()
{
  if (m_readback_fence)
  {
    glDeleteSync(m_readback_fence);
    m_readback_fence = nullptr;
  }
  m_readback_requests.clear();
}

void
WebGLVideoSystem::prepare_fsr()
{
  if (m_fsr_prepared)
    return;
  m_fsr_prepared = true;
  if (!m_context)
    return;

  try
  {
    m_easu_program = create_program(POST_VERTEX_SHADER, EASU_FRAGMENT_SHADER);
    m_rcas_program = create_program(POST_VERTEX_SHADER, RCAS_FRAGMENT_SHADER);
  }
  catch (const std::exception& err)
  {
    log_warning << "FSR unavailable in WebGL 2 (shader build failed): " << err.what() << std::endl;
    if (m_easu_program)
      glDeleteProgram(m_easu_program);
    m_easu_program = 0;
    return;
  }
  m_easu_source_uniform = glGetUniformLocation(m_easu_program, "u_source");
  m_easu_in_size_uniform = glGetUniformLocation(m_easu_program, "u_in_size");
  m_easu_out_size_uniform = glGetUniformLocation(m_easu_program, "u_out_size");
  m_rcas_source_uniform = glGetUniformLocation(m_rcas_program, "u_source");
  m_rcas_sharp_uniform = glGetUniformLocation(m_rcas_program, "u_sharpness");
  m_rcas_enabled_uniform = glGetUniformLocation(m_rcas_program, "u_enabled");

  // EASU output has negative lobes and overshoot, which an 8-bit target
  // would clip (RCAS then builds grid artifacts out of the clipped values),
  // so the EASU -> RCAS intermediate must be half-float. Rendering to it
  // needs EXT_color_buffer_float (or the half-float variant); probe it with
  // a real framebuffer. Without it Sharpen Only still works and the
  // upscaling presets fall back to the normal full-resolution frame.
  const EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_get_current_context();
  if (ctx)
  {
    emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_float");
    emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_half_float");
  }
  {
    WebGLTexture probe(4, 4, true);
    m_fsr_half_float = probe.get_framebuffer() != 0;
  }
  m_fsr_ready = true;
  // Braces matter: log_warning expands to a bare `if`, so an unbraced `else`
  // would bind to that inner `if` and the info line would never print.
  if (!m_fsr_half_float)
  {
    log_warning << "WebGL 2: no half-float render target (EXT_color_buffer_float); "
                   "FSR upscaling is unavailable, Sharpen Only still works" << std::endl;
  }
  else
  {
    log_info << "WebGL 2: FSR ready" << std::endl;
  }
}

bool
WebGLVideoSystem::ui_split_active() const
{
  return g_config && m_fsr_ready && fsr::splits_ui(g_config->fsr_mode) &&
         (!fsr::upscales(g_config->fsr_mode) || m_fsr_half_float);
}

bool
WebGLVideoSystem::ensure_fsr_targets()
{
  if (m_window_width <= 0 || m_window_height <= 0)
    return false;

  const int mode = g_config->fsr_mode;
  const Size scene = fsr::scaled_size(m_window_width, m_window_height, fsr::render_scale(mode));
  if (!m_fsr_scene || m_fsr_scene->get_texture_width() != scene.width ||
      m_fsr_scene->get_texture_height() != scene.height)
  {
    m_fsr_scene.reset(new WebGLTexture(scene.width, scene.height));
    if (!m_fsr_scene->get_framebuffer())
    {
      m_fsr_scene.reset();
      return false;
    }
    m_fsr_scene_width = scene.width;
    m_fsr_scene_height = scene.height;
  }

  if (fsr::upscales(mode))
  {
    if (!m_fsr_mid || m_fsr_mid->get_texture_width() != m_window_width ||
        m_fsr_mid->get_texture_height() != m_window_height)
    {
      m_fsr_mid.reset(new WebGLTexture(m_window_width, m_window_height, true));
      if (!m_fsr_mid->get_framebuffer())
      {
        m_fsr_mid.reset();
        return false;
      }
    }
  }
  else
  {
    m_fsr_mid.reset(); // Sharpen Only reads the full-size scene directly
  }
  return true;
}

void
WebGLVideoSystem::draw_fsr_pass(GLuint source, GLuint target_fb, int width, int height)
{
  glBindFramebuffer(GL_FRAMEBUFFER, target_fb);
  glViewport(0, 0, width, height);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, source);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}

void
WebGLVideoSystem::run_fsr_chain()
{
  if (!m_fsr_scene || m_window_width <= 0 || m_window_height <= 0)
    return;
  const bool upscale = fsr::upscales(g_config->fsr_mode);
  if (upscale && !m_fsr_mid)
    return;

  glDisable(GL_BLEND);
  glDisable(GL_SCISSOR_TEST);
  glBindVertexArray(m_post_vao);

  GLuint rcas_source = m_fsr_scene->get_handle();
  if (upscale)
  {
    // EASU: reduced scene -> window-size half-float intermediate.
    glUseProgram(m_easu_program);
    glUniform1i(m_easu_source_uniform, 0);
    glUniform2f(m_easu_in_size_uniform, static_cast<float>(m_fsr_scene_width),
                static_cast<float>(m_fsr_scene_height));
    glUniform2f(m_easu_out_size_uniform, static_cast<float>(m_window_width),
                static_cast<float>(m_window_height));
    draw_fsr_pass(m_fsr_scene->get_handle(), m_fsr_mid->get_framebuffer(),
                  m_window_width, m_window_height);
    rcas_source = m_fsr_mid->get_handle();
  }

  // RCAS: sharpen into the window. Same mapping of the 0..1 setting to FSR
  // stops as the SDL_GPU path (run_world_chain).
  const float sharp = std::min(1.0f, std::max(0.0f, g_config->fsr_sharpness));
  const float stops = (1.0f - sharp) * 2.0f;
  glUseProgram(m_rcas_program);
  glUniform1i(m_rcas_source_uniform, 0);
  glUniform1f(m_rcas_sharp_uniform, std::exp2(-stops));
  glUniform1f(m_rcas_enabled_uniform, 1.0f);
  draw_fsr_pass(rcas_source, 0, m_window_width, m_window_height);

  glBindVertexArray(m_vao);
  glUseProgram(m_program);
  glActiveTexture(GL_TEXTURE0);
}

void
WebGLVideoSystem::begin_ui_phase()
{
  if (!m_split_frame || m_pass != WebGLPass::SCREEN || m_ui_phase)
    return;
  flush_pass();      // the world, into the reduced-size scene target
  run_fsr_chain();   // EASU + RCAS into the window
  m_ui_phase = true;
  m_backdrop_copied = false;
}

void
WebGLVideoSystem::run_color_transform()
{
  const auto mode = color_transform::colorblind_from_int(g_config ? g_config->colorblind_mode : 0);
  if (mode == color_transform::Colorblind::OFF || m_post_failed ||
      m_window_width <= 0 || m_window_height <= 0)
    return;

  if (!m_post_program)
  {
    try
    {
      m_post_program = create_program(POST_VERTEX_SHADER, POST_FRAGMENT_SHADER);
    }
    catch (const std::exception& err)
    {
      log_warning << "Colorblind filter unavailable: " << err.what() << std::endl;
      m_post_failed = true;
      return;
    }
    m_post_source_uniform = glGetUniformLocation(m_post_program, "u_source");
    m_post_rows_uniform[0] = glGetUniformLocation(m_post_program, "u_row0");
    m_post_rows_uniform[1] = glGetUniformLocation(m_post_program, "u_row1");
    m_post_rows_uniform[2] = glGetUniformLocation(m_post_program, "u_row2");
  }

  // Snapshot the finished frame, then redraw it through the matrix.
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  ensure_backdrop(m_window_width, m_window_height);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, m_backdrop);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, m_window_width, m_window_height);

  glDisable(GL_BLEND);
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, m_window_width, m_window_height);
  glUseProgram(m_post_program);
  glUniform1i(m_post_source_uniform, 1);
  const auto m = color_transform::correction_matrix(mode);
  for (int row = 0; row < 3; ++row)
    glUniform3f(m_post_rows_uniform[row], m[static_cast<size_t>(row * 3)],
                m[static_cast<size_t>(row * 3 + 1)], m[static_cast<size_t>(row * 3 + 2)]);
  glBindVertexArray(m_post_vao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glBindVertexArray(m_vao);
  glUseProgram(m_program);
  glActiveTexture(GL_TEXTURE0);
  m_backdrop_copied = false;
}

void
WebGLVideoSystem::flip()
{
  // Normally closed by the compositor; make sure nothing recorded is lost.
  if (m_pass != WebGLPass::NONE)
    end_pass(m_pass);

  // A split frame that never reached its UI phase still needs the upscale.
  if (m_split_frame && !m_ui_phase)
    run_fsr_chain();
  m_split_frame = false;
  m_ui_phase = false;

  // Colorblind correction last, over the world and the UI together, so the
  // screenshot shows what the player sees.
  run_color_transform();

  // The window's contents are undefined once presented, so a screenshot
  // requested by a key press is taken here, from the finished frame, right
  // before the swap.
  if (m_screenshot_pending)
  {
    m_screenshot_pending = false;
    do_take_screenshot();
  }

  glFlush();
  SDL_GL_SwapWindow(m_sdl_window.get());
  poll_lightmap_readback();
}

const WebGLTexture*
WebGLVideoSystem::white_texture() const
{
  return static_cast<const WebGLTexture*>(m_white_texture.get());
}

SDLSurfacePtr
WebGLVideoSystem::make_screenshot()
{
  // Valid between the end of the screen pass and the swap (see flip()).
  const int width = m_window_width;
  const int height = m_window_height;
  if (width <= 0 || height <= 0)
    return {};

  std::vector<Uint8> pixels(static_cast<size_t>(width) *
                            static_cast<size_t>(height) * 4);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

  SDLSurfacePtr surface = SDLSurface::create_rgba(width, height);
  Uint8* dst = static_cast<Uint8*>(surface->pixels);
  const size_t row_bytes = static_cast<size_t>(width) * 4;
  for (int y = 0; y < height; ++y)
  {
    const Uint8* src = pixels.data() +
      static_cast<size_t>(height - 1 - y) * row_bytes;
    std::memcpy(dst + static_cast<size_t>(y) * surface->pitch,
                src, row_bytes);
  }
  return surface;
}
