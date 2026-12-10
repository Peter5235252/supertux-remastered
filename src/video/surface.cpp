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

#include "video/surface.hpp"

#include <sstream>

#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"
#include "util/file_system.hpp"
#include "util/log.hpp"
#include "util/string_util.hpp"
#include "video/texture.hpp"
#include "video/texture_manager.hpp"
#include "video/video_system.hpp"

struct Surface::LazyTexture
{
  std::function<TexturePtr()> load;
  TexturePtr texture;

  const TexturePtr& get()
  {
    if (!texture && load)
    {
      texture = load();
      load = nullptr;
    }
    return texture;
  }
};

SurfacePtr
Surface::from_reader(const ReaderMapping& mapping, const std::optional<Rect>& rect, const std::string& filename)
{
  TexturePtr diffuse_texture;
  std::optional<ReaderMapping> diffuse_texture_mapping;
  if (mapping.get("diffuse-texture", diffuse_texture_mapping))
  {
    diffuse_texture = TextureManager::current()->get(*diffuse_texture_mapping, rect);
  }

  TexturePtr displacement_texture;
  std::optional<ReaderMapping> displacement_texture_mapping;
  if (mapping.get("displacement-texture", displacement_texture_mapping))
  {
    displacement_texture = TextureManager::current()->get(*displacement_texture_mapping, rect);
  }

  Flip flip = NO_FLIP;
  std::vector<bool> flip_v;
  if (mapping.get("flip", flip_v))
  {
    flip ^= flip_v[0] ? HORIZONTAL_FLIP : NO_FLIP;
    flip ^= flip_v[1] ? VERTICAL_FLIP : NO_FLIP;
  }

  auto surface = new Surface(diffuse_texture, displacement_texture, flip, filename);
  return SurfacePtr(surface);
}

SurfacePtr
Surface::from_file(const std::string& filename, const std::optional<Rect>& rect)
{
  if (StringUtil::has_suffix(filename, ".surface"))
  {
    ReaderDocument doc = ReaderDocument::from_file(filename);
    ReaderObject object = doc.get_root();
    if (object.get_name() != "supertux-surface")
    {
      std::ostringstream msg;
      msg << filename << ": error: not a 'supertux-surface' file";
      throw std::runtime_error(msg.str());
    }
    else
    {
      return Surface::from_reader(object.get_mapping(), rect, filename);
    }
  }
  else
  {
    // The file is decoded and uploaded on first use (see get_texture()), so
    // a tile set with thousands of images does not load every one at startup.
    auto lazy = std::make_shared<LazyTexture>();
    lazy->load = [filename, rect]() {
      auto textureManager = TextureManager::current();
      return rect ? textureManager->get(filename, *rect) : textureManager->get(filename);
    };

    if (rect)
    {
      // A sub-rectangle has a known size without reading the image.
      return SurfacePtr(new Surface(lazy, Rect(0, 0, rect->get_width(), rect->get_height()),
                                    NO_FLIP, filename));
    }
    else
    {
      return SurfacePtr(new Surface(lazy, NO_FLIP, filename));
    }
  }
}

Surface::Surface(const TexturePtr& diffuse_texture,
                 const TexturePtr& displacement_texture,
                 Flip flip, const std::string& filename) :
  m_diffuse_texture(diffuse_texture),
  m_displacement_texture(displacement_texture),
  m_lazy(),
  m_region(0, 0, m_diffuse_texture->get_image_width(), m_diffuse_texture->get_image_height()),
  m_region_known(true),
  m_flip(flip),
  m_source_filename(filename)
{
}

Surface::Surface(const std::shared_ptr<LazyTexture>& lazy, const Rect& region,
                 Flip flip, const std::string& filename) :
  m_diffuse_texture(),
  m_displacement_texture(),
  m_lazy(lazy),
  m_region(region),
  m_region_known(true),
  m_flip(flip),
  m_source_filename(filename)
{
}

Surface::Surface(const std::shared_ptr<LazyTexture>& lazy, Flip flip, const std::string& filename) :
  m_diffuse_texture(),
  m_displacement_texture(),
  m_lazy(lazy),
  m_region(),
  m_region_known(false),
  m_flip(flip),
  m_source_filename(filename)
{
}

Surface::Surface(const TexturePtr& diffuse_texture,
                 const TexturePtr& displacement_texture,
                 const Rect& region,
                 Flip flip, const std::string& filename) :
  m_diffuse_texture(diffuse_texture),
  m_displacement_texture(displacement_texture),
  m_lazy(),
  m_region(region),
  m_region_known(true),
  m_flip(flip),
  m_source_filename(filename)
{
}

SurfacePtr
Surface::from_texture(const TexturePtr& texture)
{
  return SurfacePtr(new Surface(texture, TexturePtr(), NO_FLIP));
}

Surface::~Surface()
{
}

SurfacePtr
Surface::clone(Flip flip) const
{
  if (m_lazy && !m_diffuse_texture)
  {
    // The copy shares the pending texture (and learns the size from it).
    if (m_region_known)
      return SurfacePtr(new Surface(m_lazy, m_region, m_flip ^ flip, m_source_filename));
    return SurfacePtr(new Surface(m_lazy, m_flip ^ flip, m_source_filename));
  }
  return SurfacePtr(new Surface(m_diffuse_texture,
                                m_displacement_texture,
                                get_region(),
                                m_flip ^ flip,
                                m_source_filename));
}

SurfacePtr
Surface::region(const Rect& rect) const
{
  if (m_lazy && !m_diffuse_texture)
    return SurfacePtr(new Surface(m_lazy, rect, m_flip, ""));
  return SurfacePtr(new Surface(m_diffuse_texture,
                                m_displacement_texture,
                                rect,
                                m_flip));
}

TexturePtr
Surface::get_texture() const
{
  if (!m_diffuse_texture && m_lazy)
  {
    m_diffuse_texture = m_lazy->get();
    if (!m_region_known && m_diffuse_texture)
    {
      m_region = Rect(0, 0, m_diffuse_texture->get_image_width(), m_diffuse_texture->get_image_height());
      m_region_known = true;
    }
  }
  return m_diffuse_texture;
}

Rect
Surface::get_region() const
{
  if (!m_region_known)
    get_texture();
  return m_region;
}

TexturePtr
Surface::get_displacement_texture() const
{
  return m_displacement_texture;
}

int
Surface::get_width() const
{
  return get_region().get_width();
}

int
Surface::get_height() const
{
  return get_region().get_height();
}
