//  SuperTux
//  Copyright (C) 2006 Matthias Braun <matze@braunis.de>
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

#include <functional>
#include <memory>
#include <string>
#include <optional>

#include "math/rect.hpp"
#include "math/vector.hpp"
#include "video/flip.hpp"
#include "video/surface_ptr.hpp"
#include "video/texture_ptr.hpp"

class ReaderMapping;
class SurfaceData;

/** A rectangular image.  The class basically holds a reference to a
    texture with additional UV coordinates that specify a rectangular
    area on this texture */
class Surface final
{
public:
  static SurfacePtr from_texture(const TexturePtr& texture);
  static SurfacePtr from_file(const std::string& filename, const std::optional<Rect>& rect = std::nullopt);
  static SurfacePtr from_reader(const ReaderMapping& mapping, const std::optional<Rect>& rect = std::nullopt, const std::string& filename = "");

private:
  /** Texture that is created the first time a Surface needs it. Shared
      between a surface and the surfaces made from it by region()/clone(). */
  struct LazyTexture;

  Surface(const TexturePtr& diffuse_texture, const TexturePtr& displacement_texture, Flip flip, const std::string& filename = "");
  Surface(const std::shared_ptr<LazyTexture>& lazy, const Rect& region, Flip flip, const std::string& filename);
  Surface(const std::shared_ptr<LazyTexture>& lazy, Flip flip, const std::string& filename);
  Surface(const TexturePtr& diffuse_texture, const TexturePtr& displacement_texture, const Rect& region, Flip flip, const std::string& filename = "");

public:
  ~Surface();

  SurfacePtr region(const Rect& rect) const;
  SurfacePtr clone(Flip flip = NO_FLIP) const;

  /** Returns the diffuse texture; an image file is read and uploaded here the
      first time it is needed, not when the Surface is created. */
  TexturePtr get_texture() const;
  TexturePtr get_displacement_texture() const;
  Rect get_region() const;
  int get_width() const;
  int get_height() const;
  inline Flip get_flip() const { return m_flip; }
  inline const std::string& get_filename() const { return m_source_filename; }

private:
  mutable TexturePtr m_diffuse_texture;
  const TexturePtr m_displacement_texture;
  std::shared_ptr<LazyTexture> m_lazy;
  /** Only valid while m_region_known is false when the size of the whole
      image is needed. */
  mutable Rect m_region;
  mutable bool m_region_known;
  const Flip m_flip;
  const std::string m_source_filename;

private:
  Surface& operator=(const Surface&) = delete;
};
