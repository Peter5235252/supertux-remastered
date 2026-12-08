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

#pragma once

#include <string>

/** Data files that the browser build fetches on demand (see
    tools/web-assets.py and docs/web-assets.md). On every other platform all
    data is local and these are no-ops. */
namespace web_assets {

#ifdef __EMSCRIPTEN__

/** Reads the list of fetched-on-demand files from the data directory. */
void init(const std::string& datadir);

/** Blocks (yielding to the browser) until the data file `path` has been
    fetched into the file system. Returns at once for files that shipped in
    the first download, and for anything the list does not know. */
bool ensure(const std::string& path);

/** For a music file: true when everything it plays is available, so
    playing it will not block. Otherwise starts fetching it and returns false. */
bool music_ready(const std::string& music_file);

/** Fetches all lazily fetched files under `prefix` in parallel (e.g. "locale/"). */
void ensure_prefix(const std::string& prefix);

#else

inline void init(const std::string&) {}
inline bool ensure(const std::string&) { return true; }
inline bool music_ready(const std::string&) { return true; }
inline void ensure_prefix(const std::string&) {}

#endif

} // namespace web_assets
