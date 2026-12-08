//  SuperTux - Unit tests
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

#include <gtest/gtest.h>

#include "video/color_transform.hpp"

using namespace color_transform;

namespace {
const Colorblind ALL_MODES[] = {Colorblind::PROTANOPIA, Colorblind::DEUTERANOPIA, Colorblind::TRITANOPIA};
}

TEST(ColorTransformTest, off_is_identity)
{
  EXPECT_EQ(simulation_matrix(Colorblind::OFF), identity_matrix());
  EXPECT_EQ(correction_matrix(Colorblind::OFF), identity_matrix());
}

TEST(ColorTransformTest, from_int_rejects_out_of_range)
{
  EXPECT_EQ(colorblind_from_int(0), Colorblind::OFF);
  EXPECT_EQ(colorblind_from_int(1), Colorblind::PROTANOPIA);
  EXPECT_EQ(colorblind_from_int(2), Colorblind::DEUTERANOPIA);
  EXPECT_EQ(colorblind_from_int(3), Colorblind::TRITANOPIA);
  EXPECT_EQ(colorblind_from_int(4), Colorblind::OFF);
  EXPECT_EQ(colorblind_from_int(-1), Colorblind::OFF);
  EXPECT_EQ(colorblind_from_int(1000000), Colorblind::OFF);
}

TEST(ColorTransformTest, simulation_rows_sum_to_one)
{
  // Machado et al. matrices keep achromatic colors achromatic: each row sums to 1.
  for (Colorblind mode : ALL_MODES)
  {
    const Matrix3 m = simulation_matrix(mode);
    for (size_t row = 0; row < 3; ++row)
      EXPECT_NEAR(m[row * 3] + m[row * 3 + 1] + m[row * 3 + 2], 1.0f, 1e-4f) << "mode " << static_cast<int>(mode);
  }
}

TEST(ColorTransformTest, known_machado_values)
{
  const Matrix3 prot = simulation_matrix(Colorblind::PROTANOPIA);
  EXPECT_FLOAT_EQ(prot[0], 0.152286f);
  EXPECT_FLOAT_EQ(prot[8], 1.051998f);
  const Matrix3 deut = simulation_matrix(Colorblind::DEUTERANOPIA);
  EXPECT_FLOAT_EQ(deut[0], 0.367322f);
  EXPECT_FLOAT_EQ(deut[4], 0.672501f);
  const Matrix3 trit = simulation_matrix(Colorblind::TRITANOPIA);
  EXPECT_FLOAT_EQ(trit[0], 1.255528f);
  EXPECT_FLOAT_EQ(trit[7], 0.691367f);
}

TEST(ColorTransformTest, correction_keeps_white_and_grays)
{
  for (Colorblind mode : ALL_MODES)
  {
    const Matrix3 m = correction_matrix(mode);
    for (float gray : {0.0f, 0.18f, 0.5f, 1.0f})
    {
      const auto out = multiply(m, {gray, gray, gray});
      for (float c : out)
        EXPECT_NEAR(c, gray, 1e-4f) << "mode " << static_cast<int>(mode) << " gray " << gray;
    }
  }
}

TEST(ColorTransformTest, correction_changes_saturated_colors)
{
  // Pure red and green must move for the red/green modes (that is the point).
  for (Colorblind mode : {Colorblind::PROTANOPIA, Colorblind::DEUTERANOPIA})
  {
    const Matrix3 m = correction_matrix(mode);
    EXPECT_NE(multiply(m, {1.0f, 0.0f, 0.0f}), (std::array<float, 3>{1.0f, 0.0f, 0.0f}));
    EXPECT_NE(multiply(m, {0.0f, 1.0f, 0.0f}), (std::array<float, 3>{0.0f, 1.0f, 0.0f}));
  }
  // Tritanopia moves blue.
  const Matrix3 t = correction_matrix(Colorblind::TRITANOPIA);
  EXPECT_NE(multiply(t, {0.0f, 0.0f, 1.0f}), (std::array<float, 3>{0.0f, 0.0f, 1.0f}));
}

TEST(ColorTransformTest, correction_is_in_plus_shifted_error)
{
  // Hand check for deuteranopia: out = in + E*(in - S*in), E = [0 0 0; .7 1 0; .7 0 1].
  const std::array<float, 3> in = {0.8f, 0.3f, 0.2f};
  const auto sim = multiply(simulation_matrix(Colorblind::DEUTERANOPIA), in);
  const float err_r = in[0] - sim[0];
  const float err_g = in[1] - sim[1];
  const float err_b = in[2] - sim[2];
  const auto out = multiply(correction_matrix(Colorblind::DEUTERANOPIA), in);
  EXPECT_NEAR(out[0], in[0], 1e-5f);
  EXPECT_NEAR(out[1], in[1] + 0.7f * err_r + err_g, 1e-5f);
  EXPECT_NEAR(out[2], in[2] + 0.7f * err_r + err_b, 1e-5f);
}

TEST(ColorTransformTest, srgb_round_trip)
{
  for (float v = 0.0f; v <= 1.0f; v += 0.05f)
    EXPECT_NEAR(linear_to_srgb(srgb_to_linear(v)), v, 1e-4f);
  EXPECT_NEAR(srgb_to_linear(0.5f), 0.2140f, 1e-3f);
  EXPECT_FLOAT_EQ(srgb_to_linear(2.0f), 1.0f); // clamped
  EXPECT_FLOAT_EQ(linear_to_srgb(-1.0f), 0.0f);
}
