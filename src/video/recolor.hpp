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

#include <string>

struct SDL_Surface;

/** Recoloring of the dark body of a penguin sprite, done once when an image is loaded.
 *
 *  A multiplying tint (Sprite::set_color) cannot do this well: it also stains the white belly,
 *  the eyes and the orange beak and feet. The Tux art has no layers or masks, but its parts are
 *  easy to tell apart by color: the body is dark and nearly neutral, the belly and eyes are
 *  bright, the beak and feet are strongly saturated. So only pixels that are both dark and
 *  low in saturation are recolored (with soft edges); everything else is left alone.
 *
 *  A recolored copy of an image is requested by appending a fragment to its file name, e.g.
 *  "images/creatures/tux/big/stand-0.png#recolor=205,600,1800,0". The texture manager loads
 *  the plain file and applies the recolor before the texture is made, so it works the same in
 *  every renderer (the work happens on the CPU, before upload). */
struct Recolor
{
  int hue = 0;          //< target hue of the body, in degrees (0..359)
  int saturation = 0;   //< target saturation of the body, in thousandths (0..1000)
  int gain = 1000;      //< brightness multiplier of the body, in thousandths (dark art needs a lift)
  int accent_shift = 0; //< hue shift of the saturated parts (beak, feet) in degrees; 0 leaves them alone

  /** True when applying this changes nothing. */
  bool is_identity() const { return saturation == 0 && gain == 1000 && accent_shift == 0; }

  bool operator==(const Recolor& other) const
  {
    return hue == other.hue && saturation == other.saturation && gain == other.gain &&
           accent_shift == other.accent_shift;
  }
};

namespace recolor {

/** "#recolor=H,S,G,A" */
std::string make_fragment(const Recolor& recolor);

/** `filename` plus the fragment of `recolor`; the plain name for an identity recolor. */
std::string append_fragment(const std::string& filename, const Recolor& recolor);

/** Splits "name.png#recolor=..." into the plain name and the recolor. Returns false (and leaves
 *  the outputs alone) when there is no valid fragment. */
bool split_fragment(const std::string& filename, std::string& base, Recolor& recolor);

/** The part of a file name from '#' on ("" if none), so a sprite file can pass it on to its images. */
std::string fragment_of(const std::string& filename);

/** Recolors one pixel (straight, non-premultiplied 8-bit channels). */
void pixel(const Recolor& recolor, unsigned char& r, unsigned char& g, unsigned char& b);

/** Recolors every pixel of an RGBA surface in place; other formats are converted first. */
void apply(SDL_Surface*& surface, const Recolor& recolor);

} // namespace recolor
