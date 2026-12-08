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

#include "video/color_transform.hpp"

#include <algorithm>
#include <cmath>

namespace color_transform {

Colorblind
colorblind_from_int(int value)
{
  if (value < 0 || value >= COLORBLIND_MODE_COUNT)
    return Colorblind::OFF;
  return static_cast<Colorblind>(value);
}

Matrix3
identity_matrix()
{
  return {1.0f, 0.0f, 0.0f,
          0.0f, 1.0f, 0.0f,
          0.0f, 0.0f, 1.0f};
}

Matrix3
simulation_matrix(Colorblind mode)
{
  // Machado et al. 2009, severity 1.0 (complete dichromacy), linear RGB.
  // Rows sum to 1, so white and grays are unchanged.
  switch (mode)
  {
    case Colorblind::PROTANOPIA:
      return { 0.152286f, 1.052583f, -0.204868f,
               0.114503f, 0.786281f,  0.099216f,
              -0.003882f, -0.048116f, 1.051998f};
    case Colorblind::DEUTERANOPIA:
      return { 0.367322f, 0.860646f, -0.227968f,
               0.280085f, 0.672501f,  0.047413f,
              -0.011820f, 0.042940f,  0.968881f};
    case Colorblind::TRITANOPIA:
      return { 1.255528f, -0.076749f, -0.178779f,
              -0.078411f,  0.930809f,  0.147602f,
               0.004733f,  0.691367f,  0.303900f};
    case Colorblind::OFF:
      break;
  }
  return identity_matrix();
}

Matrix3
correction_matrix(Colorblind mode)
{
  if (mode == Colorblind::OFF)
    return identity_matrix();

  // Error redistribution (rows: output channel, columns: error in R, G, B).
  Matrix3 shift;
  if (mode == Colorblind::TRITANOPIA)
  {
    shift = {0.0f, 0.0f, 1.0f,
             0.0f, 0.0f, 0.7f,
             0.0f, 0.0f, 0.0f};
  }
  else
  {
    shift = {0.0f, 0.0f, 0.0f,
             0.7f, 1.0f, 0.0f,
             0.7f, 0.0f, 1.0f};
  }

  const Matrix3 sim = simulation_matrix(mode);

  // error = (I - S) * in ; out = in + shift * error = (I + shift * (I - S)) * in
  Matrix3 err;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c)
      err[static_cast<size_t>(r * 3 + c)] =
        (r == c ? 1.0f : 0.0f) - sim[static_cast<size_t>(r * 3 + c)];

  Matrix3 result = identity_matrix();
  for (int r = 0; r < 3; ++r)
  {
    for (int c = 0; c < 3; ++c)
    {
      float sum = 0.0f;
      for (int k = 0; k < 3; ++k)
        sum += shift[static_cast<size_t>(r * 3 + k)] * err[static_cast<size_t>(k * 3 + c)];
      result[static_cast<size_t>(r * 3 + c)] += sum;
    }
  }
  return result;
}

std::array<float, 3>
multiply(const Matrix3& m, const std::array<float, 3>& v)
{
  std::array<float, 3> out{};
  for (size_t r = 0; r < 3; ++r)
    out[r] = m[r * 3] * v[0] + m[r * 3 + 1] * v[1] + m[r * 3 + 2] * v[2];
  return out;
}

float
srgb_to_linear(float c)
{
  c = std::min(1.0f, std::max(0.0f, c));
  return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

float
linear_to_srgb(float c)
{
  c = std::min(1.0f, std::max(0.0f, c));
  return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

} // namespace color_transform
