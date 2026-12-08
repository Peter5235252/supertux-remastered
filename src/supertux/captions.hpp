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

#include <optional>
#include <string>

class DrawingContext;

/** Subtitles for narration (the clips in data/speech/).
 *
 *  Scripts play narration with play_sound("speech/....ogg"); that call goes
 *  through Captions::on_sound_played(). When the "Captions" option is on and
 *  the file has an entry in Captions::find() (captions.cpp), the text is shown
 *  at the bottom of the screen for the length of the clip. The entries are
 *  plain _("...") calls so xgettext extracts them for translation like every
 *  other string; a new narration clip needs one `if` there. */
namespace Captions {

struct Caption
{
  std::string text; ///< translated text
  float duration; ///< seconds the clip plays
};

/** Finds the caption for a sound file (path as passed to play_sound()). */
std::optional<Caption> find(const std::string& sound_file);

/** Called whenever a script plays a sound. Shows the caption (and replaces
 *  the current one) when captions are enabled. `now` is real time in seconds. */
void on_sound_played(const std::string& sound_file, float now);

/** Text that is currently shown, empty when none. Visible for tests. */
const std::string& current_text(float now);

void clear();

void draw(DrawingContext& context, float now);

} // namespace Captions
