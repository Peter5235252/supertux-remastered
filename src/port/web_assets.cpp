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

#ifdef __EMSCRIPTEN__

#include "port/web_assets.hpp"

#include <emscripten.h>
#include <physfs.h>

#include <fstream>
#include <iostream>
#include <sstream>
#include <unordered_set>

#include "util/lazy_assets.hpp"

// The page (web/supertux-shell.html, web/supertux-assets.js) provides
// window.supertuxAssets; the game only asks it three questions.

// Resolves when the file is in the file system (or its download failed).
EM_ASYNC_JS(int, supertux_js_assets_ensure, (const char* path, const char* kind), {
  const assets = window.supertuxAssets;
  if (!assets) return 1;
  return (await assets.ensure(UTF8ToString(path), UTF8ToString(kind))) ? 1 : 0;
});

// Non-blocking: is the file's download finished (successfully or not)? Starts it if not.
EM_JS(int, supertux_js_assets_settled, (const char* path), {
  const assets = window.supertuxAssets;
  if (!assets) return 1;
  return assets.settled(UTF8ToString(path)) ? 1 : 0;
});

EM_ASYNC_JS(void, supertux_js_assets_ensure_prefix, (const char* prefix), {
  const assets = window.supertuxAssets;
  if (assets) await assets.ensurePrefix(UTF8ToString(prefix));
});

namespace web_assets {

namespace {

LazyAssets s_assets;
std::unordered_set<std::string> s_ready;

} // namespace

void
init(const std::string& datadir)
{
  std::ifstream in(datadir + "/web-assets.txt", std::ios::binary);
  if (!in)
  {
    std::cerr << "[assets] no web-assets.txt in " << datadir << ": every file is local" << std::endl;
    return;
  }
  std::stringstream text;
  text << in.rdbuf();
  if (!s_assets.parse(text.str()))
    std::cerr << "[assets] web-assets.txt is malformed; every file is treated as local" << std::endl;
  else
    std::cerr << "[assets] " << s_assets.size() << " files are fetched on demand" << std::endl;
}

bool
ensure(const std::string& path)
{
  if (s_assets.empty())
    return true;
  const LazyAssets::Entry* entry = s_assets.find(path);
  if (entry == nullptr)
    return true;

  const std::string key = LazyAssets::normalize(path);
  if (s_ready.count(key))
    return true;

  const char* kind = entry->tier == LazyAssets::Tier::BULK ? "bulk" : "lazy";
  if (!supertux_js_assets_settled(key.c_str()))
  {
    // Visible in the console and in the smoke test: before the first frame this
    // means tools/web-core-files.txt is missing a file the title screen opens.
    std::cerr << "[assets] waiting for " << key << " (" << kind << ")" << std::endl;
  }
  const bool ok = supertux_js_assets_ensure(key.c_str(), kind) != 0;
  if (ok)
    s_ready.insert(key);
  else
    std::cerr << "[assets] could not fetch " << key << std::endl;
  return ok;
}

bool
music_ready(const std::string& music_file)
{
  if (s_assets.empty())
    return true;
  const std::string* needs = s_assets.dependency(music_file);
  if (needs == nullptr)
  {
    // Not a descriptor with a lazy track: a track opened directly, or a local file.
    const LazyAssets::Entry* entry = s_assets.find(music_file);
    if (entry == nullptr)
      return true;
    const std::string key = LazyAssets::normalize(music_file);
    if (s_ready.count(key))
      return true;
    if (supertux_js_assets_settled(key.c_str()))
    {
      s_ready.insert(key);
      return true;
    }
    return false;
  }
  if (s_ready.count(*needs))
    return true;
  if (supertux_js_assets_settled(needs->c_str()))
  {
    s_ready.insert(*needs);
    return true;
  }
  return false;
}

void
ensure_prefix(const std::string& prefix)
{
  if (s_assets.empty())
    return;
  supertux_js_assets_ensure_prefix(LazyAssets::normalize(prefix).c_str());
}

} // namespace web_assets

// Linked with -Wl,--wrap=PHYSFS_openRead: every open of a data file first makes
// sure the file has been fetched. (exists(), stat() and directory listings see
// empty placeholder files for the fetched-later ones, so they need no hook.)
extern "C" {

PHYSFS_File* __real_PHYSFS_openRead(const char* filename);

PHYSFS_File*
__wrap_PHYSFS_openRead(const char* filename)
{
  if (filename != nullptr)
    web_assets::ensure(filename);
  return __real_PHYSFS_openRead(filename);
}

}

#endif // __EMSCRIPTEN__
