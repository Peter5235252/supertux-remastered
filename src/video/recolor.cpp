//  SuperTux
//  Copyright (C) 2026 SuperTux Remastered contributors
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

#include "video/recolor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include <SDL3/SDL.h>

namespace {

const char* const FRAGMENT_PREFIX = "#recolor=";

float smoothstep(float a, float b, float x)
{
  const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

void rgb_to_hsv(float r, float g, float b, float& h, float& s, float& v)
{
  const float mx = std::max({r, g, b});
  const float mn = std::min({r, g, b});
  const float d = mx - mn;
  v = mx;
  s = mx > 0.0f ? d / mx : 0.0f;
  if (d <= 0.0f)
  {
    h = 0.0f;
    return;
  }
  if (mx == r)
    h = 60.0f * std::fmod((g - b) / d, 6.0f);
  else if (mx == g)
    h = 60.0f * ((b - r) / d + 2.0f);
  else
    h = 60.0f * ((r - g) / d + 4.0f);
  if (h < 0.0f)
    h += 360.0f;
}

void hsv_to_rgb(float h, float s, float v, float& r, float& g, float& b)
{
  h = std::fmod(h, 360.0f);
  if (h < 0.0f)
    h += 360.0f;
  const float c = v * s;
  const float x = c * (1.0f - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
  const float m = v - c;
  float rr = 0.0f, gg = 0.0f, bb = 0.0f;
  switch (static_cast<int>(h / 60.0f))
  {
    case 0: rr = c; gg = x; break;
    case 1: rr = x; gg = c; break;
    case 2: gg = c; bb = x; break;
    case 3: gg = x; bb = c; break;
    case 4: rr = x; bb = c; break;
    default: rr = c; bb = x; break;
  }
  r = rr + m;
  g = gg + m;
  b = bb + m;
}

unsigned char to_byte(float v)
{
  return static_cast<unsigned char>(std::clamp(std::lround(v * 255.0f), 0L, 255L));
}

} // namespace

namespace recolor {

std::string
make_fragment(const Recolor& r)
{
  char buffer[64];
  std::snprintf(buffer, sizeof(buffer), "%s%d,%d,%d,%d", FRAGMENT_PREFIX, r.hue, r.saturation, r.gain, r.accent_shift);
  return buffer;
}

std::string
append_fragment(const std::string& filename, const Recolor& r)
{
  return r.is_identity() ? filename : filename + make_fragment(r);
}

std::string
fragment_of(const std::string& filename)
{
  const size_t pos = filename.find(FRAGMENT_PREFIX);
  return pos == std::string::npos ? std::string() : filename.substr(pos);
}

bool
split_fragment(const std::string& filename, std::string& base, Recolor& r)
{
  const size_t pos = filename.find(FRAGMENT_PREFIX);
  if (pos == std::string::npos)
    return false;

  Recolor parsed;
  char trailing = 0;
  if (std::sscanf(filename.c_str() + pos + std::char_traits<char>::length(FRAGMENT_PREFIX), "%d,%d,%d,%d%c",
                  &parsed.hue, &parsed.saturation, &parsed.gain, &parsed.accent_shift, &trailing) != 4)
    return false;

  parsed.hue = ((parsed.hue % 360) + 360) % 360;
  parsed.saturation = std::clamp(parsed.saturation, 0, 1000);
  parsed.gain = std::clamp(parsed.gain, 100, 4000);
  parsed.accent_shift = std::clamp(parsed.accent_shift, -180, 180);

  base = filename.substr(0, pos);
  r = parsed;
  return true;
}

void
pixel(const Recolor& rc, unsigned char& r8, unsigned char& g8, unsigned char& b8)
{
  if (rc.is_identity())
    return;

  const float r = static_cast<float>(r8) / 255.0f;
  const float g = static_cast<float>(g8) / 255.0f;
  const float b = static_cast<float>(b8) / 255.0f;
  float h, s, v;
  rgb_to_hsv(r, g, b, h, s, v);

  // Body: dark and nearly neutral. Soft edges so the antialiased outline does not show a seam.
  const float body = (1.0f - smoothstep(0.26f, 0.40f, s)) * (1.0f - smoothstep(0.46f, 0.64f, v));
  // Accent (beak and feet): strongly saturated and not dark.
  const float accent = rc.accent_shift != 0 ? smoothstep(0.45f, 0.65f, s) * smoothstep(0.30f, 0.50f, v) : 0.0f;

  float nr = r, ng = g, nb = b;
  if (body > 0.0f)
  {
    // Very dark pixels (the outline) stay neutral, so the shape keeps its crisp black edge.
    const float ns = static_cast<float>(rc.saturation) / 1000.0f * smoothstep(0.02f, 0.22f, v);
    const float nv = std::min(1.0f, v * static_cast<float>(rc.gain) / 1000.0f);
    float tr, tg, tb;
    hsv_to_rgb(static_cast<float>(rc.hue), ns, nv, tr, tg, tb);
    nr += (tr - nr) * body;
    ng += (tg - ng) * body;
    nb += (tb - nb) * body;
  }
  if (accent > 0.0f)
  {
    float tr, tg, tb;
    hsv_to_rgb(h + static_cast<float>(rc.accent_shift), s, v, tr, tg, tb);
    nr += (tr - nr) * accent;
    ng += (tg - ng) * accent;
    nb += (tb - nb) * accent;
  }

  r8 = to_byte(nr);
  g8 = to_byte(ng);
  b8 = to_byte(nb);
}

void
apply(SDL_Surface*& surface, const Recolor& rc)
{
  if (!surface || rc.is_identity())
    return;

  if (surface->format != SDL_PIXELFORMAT_RGBA32)
  {
    SDL_Surface* converted = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    if (!converted)
      return; // keep the plain image rather than lose it
    SDL_DestroySurface(surface);
    surface = converted;
  }

  if (!SDL_LockSurface(surface))
    return;
  for (int y = 0; y < surface->h; ++y)
  {
    unsigned char* row = static_cast<unsigned char*>(surface->pixels) + static_cast<size_t>(y) * static_cast<size_t>(surface->pitch);
    for (int x = 0; x < surface->w; ++x)
    {
      unsigned char* p = row + static_cast<size_t>(x) * 4;
      if (p[3] != 0)
        pixel(rc, p[0], p[1], p[2]);
    }
  }
  SDL_UnlockSurface(surface);
}

} // namespace recolor
