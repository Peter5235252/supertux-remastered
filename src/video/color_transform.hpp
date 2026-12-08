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

#pragma once

#include <array>

/** Full-screen color transform for color vision deficiencies.
 *
 *  The 3x3 matrix is applied to linear-light RGB by the final presentation
 *  pass of every renderer (SDL_GPU: data/shader/gpu_fsr_rcas.frag, also the
 *  source of the WebGPU WGSL; WebGL 2: the post pass in webgl_video_system.cpp).
 *  This header holds the one definition of the matrices, so they are
 *  unit-tested and identical on every backend. */
namespace color_transform {

enum class Colorblind : int {
  OFF = 0,
  PROTANOPIA = 1,
  DEUTERANOPIA = 2,
  TRITANOPIA = 3
};

constexpr int COLORBLIND_MODE_COUNT = 4;

/** Row-major 3x3 matrix, out = M * in. */
using Matrix3 = std::array<float, 9>;

/** Clamps an arbitrary integer (for example from a config file) to a valid mode. */
Colorblind colorblind_from_int(int value);

/** Dichromacy simulation matrix (severity 1.0) for linear RGB, from
 *  Machado, Oliveira, Fernandes, "A Physiologically-based Model for
 *  Simulation of Color Vision Deficiency", IEEE TVCG 15(6), 2009.
 *  Identity for OFF. */
Matrix3 simulation_matrix(Colorblind mode);

/** Correction ("daltonization") matrix: out = in + E * (in - simulate(in)),
 *  where E moves the color information the viewer cannot see into the
 *  channels they can (the widely used error-redistribution matrices of the
 *  daltonize algorithm: R->G,B for red/green deficiency, B->R,G for blue).
 *  Folded into one matrix so the shader needs a single 3x3 multiply.
 *  Identity for OFF. */
Matrix3 correction_matrix(Colorblind mode);

Matrix3 identity_matrix();
std::array<float, 3> multiply(const Matrix3& m, const std::array<float, 3>& v);

float srgb_to_linear(float c);
float linear_to_srgb(float c);

} // namespace color_transform
