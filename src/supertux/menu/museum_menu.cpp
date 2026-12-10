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

#include "supertux/menu/museum_menu.hpp"

#include <algorithm>
#include <cctype>
#include <fmt/format.h>

#include "audio/sound_manager.hpp"
#include "gui/menu_item.hpp"
#include "gui/menu_manager.hpp"
#include "supertux/colorscheme.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/resources.hpp"
#include "util/gettext.hpp"
#include "video/drawing_context.hpp"
#include "video/sampler.hpp"
#include "video/surface.hpp"
#include "video/texture_manager.hpp"

namespace {

const Color PLAYING_COLOR(0.62f, 1.0f, 0.65f);
const Color GOLD_COLOR(1.0f, 0.85f, 0.3f);

float text_scale() { return static_cast<float>(g_config ? g_config->text_scale : 100) / 100.0f; }
bool high_contrast() { return g_config && g_config->high_contrast_hud; }
bool developer() { return g_config && g_config->developer_mode; }

/** Text that is dimmed in the normal look and stays at full strength with High Contrast. */
Color quiet_color() { return high_contrast() ? ColorScheme::Menu::default_color : ColorScheme::Menu::inactive_color; }

/** Cuts `text` with "..." so it is no wider than `max_width`. */
std::string fit_text(const FontPtr& font, const std::string& text, float max_width)
{
  if (font->get_text_width(text) <= max_width)
    return text;
  std::string cut = text;
  while (!cut.empty() && font->get_text_width(cut + "...") > max_width)
  {
    cut.pop_back();
    while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80)
      cut.pop_back(); // do not leave half of a multi-byte character
  }
  return cut + "...";
}

/** Splits `text` into lines no wider than `width` (a single longer word keeps its own line). */
std::vector<std::string> wrap_lines(const FontPtr& font, const std::string& text, float width)
{
  std::vector<std::string> lines;
  std::string rest = text;
  while (!rest.empty())
  {
    std::string overflow;
    std::string line = font->wrap_to_width(rest, width, &overflow);
    if (line.empty() || overflow == rest)
    {
      lines.push_back(rest);
      break;
    }
    lines.push_back(line);
    rest = overflow;
  }
  return lines;
}

bool less_ignoring_case(const std::string& a, const std::string& b)
{
  return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y));
  });
}

/** A row with text on the left and a value on the right; with an id it opens or plays something. */
class ItemRow final : public MenuItem
{
public:
  using Dynamic = std::function<std::pair<std::string, Color>()>;

  /** `right` is asked every frame, so a row can show whether its track is playing. */
  ItemRow(const std::string& left, Dynamic right, const std::string& widest_right, int id,
          bool dim, float max_left_width) :
    MenuItem(left, id),
    m_right(std::move(right)),
    m_widest_right(widest_right),
    m_dim(dim),
    m_max_left(max_left_width)
  {}

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool active) override
  {
    const FontPtr& font = Resources::normal_font;
    const float y = pos.y - font->get_height() / 2.0f;
    const auto [right, right_color] = m_right();
    context.color().draw_text(font, fit_text(font, get_text(), m_max_left), Vector(pos.x + 20.0f, y), ALIGN_LEFT, LAYER_GUI,
                              active ? g_config->activetextcolor : (m_dim ? quiet_color() : ColorScheme::Menu::default_color));
    context.color().draw_text(font, right, Vector(pos.x + static_cast<float>(menu_width) - 20.0f, y),
                              ALIGN_RIGHT, LAYER_GUI, right_color);
    if (m_icon)
    {
      const float h = font->get_height() * 0.9f;
      const float w = h * static_cast<float>(m_icon->get_width()) / static_cast<float>(m_icon->get_height());
      const float x = pos.x + static_cast<float>(menu_width) - 20.0f - w;
      context.color().draw_surface_scaled(m_icon, Rectf(x, pos.y - h / 2.0f, x + w, pos.y + h / 2.0f), LAYER_GUI);
    }
  }

  /** A small picture at the right edge (the lock of a locked track). */
  void set_icon(const SurfacePtr& icon) { m_icon = icon; }

  int get_width() const override
  {
    const FontPtr& font = Resources::normal_font;
    return static_cast<int>(std::min(font->get_text_width(get_text()), m_max_left) +
                            font->get_text_width(m_widest_right)) + 40 + 32;
  }

private:
  Dynamic m_right;
  std::string m_widest_right;
  bool m_dim;
  float m_max_left;
  SurfacePtr m_icon;
};

ItemRow::Dynamic fixed(const std::string& text, const Color& color)
{
  return [text, color]() { return std::make_pair(text, color); };
}

// ---------------------------------------------------------------------------
// Jukebox playback. One preview at a time; the music that was playing before the first
// preview (the title music) comes back when the last jukebox menu closes.

bool s_previewing = false;
std::string s_previous_music;
std::string s_preview_path;

void play_preview(const museum::Track& track)
{
  SoundManager* sound = SoundManager::current();
  if (!sound)
    return;
  if (!s_previewing)
  {
    s_previous_music = sound->get_current_music();
    s_previewing = true;
  }
  s_preview_path = museum::music_path(track);
  museum::start_preview(track);
  // The browser build plays silence until the file has arrived, then starts it (see SoundManager).
  sound->play_music(s_preview_path, true);
}

void stop_preview()
{
  if (!s_previewing)
    return;
  s_previewing = false;
  s_preview_path.clear();
  museum::stop_preview();
  if (SoundManager* sound = SoundManager::current())
    sound->play_music(s_previous_music, true);
  s_previous_music.clear();
}

bool is_playing(const museum::Track& track)
{
  SoundManager* sound = SoundManager::current();
  return s_previewing && sound && sound->get_current_music() == museum::music_path(track) &&
         s_preview_path == museum::music_path(track);
}

/** What the jukebox is doing right now: the track, and a line about its state. */
class ItemNowPlaying final : public MenuItem
{
public:
  ItemNowPlaying() : MenuItem("") {}

  bool skippable() const override { return true; }

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool) override
  {
    const FontPtr& font = Resources::normal_font;
    const float top = pos.y - static_cast<float>(get_height()) / 2.0f + 4.0f;
    const float cx = pos.x + static_cast<float>(menu_width) / 2.0f;
    const float max_w = static_cast<float>(menu_width) - 40.0f;

    std::string first;
    std::string second;
    Color first_color = quiet_color();
    SoundManager* sound = SoundManager::current();
    const std::string key = museum::key_from_path(s_preview_path);

    if (!s_previewing || !sound || key.empty())
    {
      first = _("Nothing playing");
      second = _("Pick a track to hear it.");
    }
    else
    {
      const museum::Descriptor descriptor = descriptor_for(key);
      first = museum::display_title(descriptor, key);
      first_color = PLAYING_COLOR;
      const std::string composer = museum::composer_text(descriptor.authors);
      if (!sound->is_music_enabled())
        second = _("Music is off. Turn it on in Options.");
      else if (sound->is_music_pending())
        second = _("The band is warming up...");
      else
        second = composer.empty() ? _("Composer unknown") :
          fmt::format(fmt::runtime(_("by {}")), composer);
    }

    context.color().draw_text(font, fit_text(font, first, max_w), Vector(cx, top), ALIGN_CENTER, LAYER_GUI, first_color);
    context.color().draw_text(font, fit_text(font, second, max_w), Vector(cx, top + font->get_height() + 2.0f),
                              ALIGN_CENTER, LAYER_GUI, quiet_color());
  }

  int get_width() const override { return static_cast<int>(420.0f * text_scale()); }

  int get_height() const override
  {
    return static_cast<int>(Resources::normal_font->get_height() * 2.0f + 2.0f + 10.0f);
  }

private:
  const museum::Descriptor& descriptor_for(const std::string& key)
  {
    if (m_key != key)
    {
      m_key = key;
      m_descriptor = museum::load_descriptor(key);
    }
    return m_descriptor;
  }

private:
  std::string m_key;
  museum::Descriptor m_descriptor;
};

// ---------------------------------------------------------------------------
// The gallery

/** Loads an image for the gallery. Pixel art gets a nearest-neighbour sampler, so whole-number
 *  scaling keeps its hard edges. The region is the whole image: textures are cached by file
 *  and region only, so naming it keeps this from sharing the smoothed copy the game may hold. */
SurfacePtr load_gallery_image(const std::string& file, bool pixel_art)
{
  SurfacePtr smooth = Surface::from_file(file);
  if (!pixel_art)
    return smooth;
  const Rect whole(0, 0, smooth->get_width(), smooth->get_height());
  TexturePtr texture = TextureManager::current()->get(file, whole,
                                                      Sampler(GL_NEAREST, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE, Vector(0.0f, 0.0f)));
  return Surface::from_texture(texture);
}

/** The page: classic image on the left, current on the right, a caption underneath. */
class ItemPairView final : public MenuItem
{
public:
  explicit ItemPairView(std::shared_ptr<int> page) :
    MenuItem(""),
    m_page(std::move(page)),
    m_classic(museum::pairs().size()),
    m_current(museum::pairs().size())
  {}

  bool skippable() const override { return true; }

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool) override
  {
    const FontPtr& font = Resources::normal_font;
    const size_t index = static_cast<size_t>(*m_page);
    const museum::Pair& pair = museum::pairs()[index];
    const museum::PairText text = museum::pair_text(index);
    load_page(index, pair);

    const float cx = pos.x + static_cast<float>(menu_width) / 2.0f;
    float y = pos.y - static_cast<float>(get_height()) / 2.0f + 4.0f;

    context.color().draw_text(font, text.name, Vector(cx, y), ALIGN_CENTER, LAYER_GUI + 1, GOLD_COLOR);
    y += font->get_height() + 6.0f;

    const float cell_w = cell_width();
    const float cell_h = cell_height();
    const float gap = 16.0f;
    const float left = cx - cell_w - gap / 2.0f;
    const float cells[2] = {left, cx + gap / 2.0f};
    const std::string captions[2] = {_("Then"), _("Now")};
    const SurfacePtr images[2] = {m_classic[index], m_current[index]};

    for (int i = 0; i < 2; ++i)
    {
      context.color().draw_text(font, captions[i], Vector(cells[i] + cell_w / 2.0f, y), ALIGN_CENTER, LAYER_GUI + 1,
                                ColorScheme::Menu::label_color);
    }
    y += font->get_height() + 4.0f;

    for (int i = 0; i < 2; ++i)
    {
      const Rectf plate(cells[i], y, cells[i] + cell_w, y + cell_h);
      if (high_contrast())
        context.color().draw_filled_rect(plate.grown(2.0f), Color(1.0f, 1.0f, 1.0f, 1.0f), 8.0f, LAYER_GUI);
      context.color().draw_filled_rect(plate, high_contrast() ? Color(0.02f, 0.03f, 0.07f, 1.0f) : Color(0.05f, 0.08f, 0.14f, 0.78f),
                                       6.0f, LAYER_GUI + 1);
      if (!images[i])
        continue;
      const Rectf dest = fit_image(images[i], plate, pair.pixel_art);
      context.color().draw_surface_scaled(images[i], dest, LAYER_GUI + 2);
    }
    y += cell_h + 8.0f;

    for (const std::string& line : wrap_lines(font, text.caption, view_width() - 24.0f))
    {
      context.color().draw_text(font, line, Vector(cx, y), ALIGN_CENTER, LAYER_GUI + 1, ColorScheme::Menu::default_color);
      y += font->get_height();
    }

    context.color().draw_text(font, fmt::format(fmt::runtime(_("{} of {}")), index + 1, museum::pairs().size()),
                              Vector(cx, pos.y + static_cast<float>(get_height()) / 2.0f - font->get_height() - 4.0f),
                              ALIGN_CENTER, LAYER_GUI + 1, quiet_color());
  }

  int get_width() const override { return static_cast<int>(view_width()) + 40; }

  int get_height() const override
  {
    const FontPtr& font = Resources::normal_font;
    return static_cast<int>(4.0f + (font->get_height() + 6.0f) + (font->get_height() + 4.0f) + cell_height() + 8.0f +
                            font->get_height() * static_cast<float>(max_caption_lines()) + 4.0f +
                            font->get_height() + 8.0f);
  }

private:
  static float cell_width() { return 228.0f * text_scale(); }
  // Grows at half the rate of the text, so a page still fits the window at 150%.
  static float cell_height() { return 200.0f * (1.0f + (text_scale() - 1.0f) * 0.5f); }
  static float view_width() { return cell_width() * 2.0f + 16.0f; }

  size_t max_caption_lines() const
  {
    size_t lines = 1;
    for (size_t i = 0; i < museum::pairs().size(); ++i)
      lines = std::max(lines, wrap_lines(Resources::normal_font, museum::pair_text(i).caption, view_width() - 24.0f).size());
    return lines;
  }

  void load_page(size_t index, const museum::Pair& pair)
  {
    // Only the page on screen is read, so a browser build fetches two images, not twelve.
    if (!m_classic[index])
      m_classic[index] = load_gallery_image(pair.classic, pair.pixel_art);
    if (!m_current[index])
      m_current[index] = load_gallery_image(pair.current, pair.pixel_art);
  }

  /** Pixel art: the largest whole-number scale that fits the plate, the same for both images of
   *  the pair so they stay comparable. Smooth art: scaled to fit, keeping its proportions. */
  Rectf fit_image(const SurfacePtr& image, const Rectf& plate, bool pixel_art) const
  {
    const float w = static_cast<float>(image->get_width());
    const float h = static_cast<float>(image->get_height());
    const float margin = 4.0f;
    const float room_w = plate.get_width() - 2.0f * margin;
    const float room_h = plate.get_height() - 2.0f * margin;
    float scale = std::min(room_w / w, room_h / h);
    float tallest = h;
    if (pixel_art)
    {
      // Pair scale: judged on the larger of the two images, so both use the same factor.
      const size_t index = static_cast<size_t>(*m_page);
      float max_w = w;
      float max_h = h;
      for (const SurfacePtr& other : {m_classic[index], m_current[index]})
      {
        if (other)
        {
          max_w = std::max(max_w, static_cast<float>(other->get_width()));
          max_h = std::max(max_h, static_cast<float>(other->get_height()));
        }
      }
      scale = std::max(1.0f, std::floor(std::min(room_w / max_w, room_h / max_h)));
      tallest = max_h;
    }
    const float dw = std::floor(w * scale);
    const float dh = std::floor(h * scale);
    const float x = std::floor(plate.get_left() + (plate.get_width() - dw) / 2.0f);
    // Pixel art stands on a shared floor, so the pair lines up like it would on a level;
    // smooth art is centered.
    float y = std::floor(plate.get_top() + (plate.get_height() - dh) / 2.0f);
    if (pixel_art)
      y = std::floor(plate.get_top() + (plate.get_height() + tallest * scale) / 2.0f - dh);
    return Rectf(x, y, x + dw, y + dh);
  }

private:
  std::shared_ptr<int> m_page;
  std::vector<SurfacePtr> m_classic;
  std::vector<SurfacePtr> m_current;
};

} // namespace

// ---------------------------------------------------------------------------

MuseumMenu::MuseumMenu(bool vault_open) :
  m_vault_open(vault_open)
{
  add_label(_("Museum"));
  add_hl();
  add_inactive(_("Mind the penguins. Please touch the exhibits."));
  add_hl();

  const int heard = museum::unlocked_count(museum::catalog(), museum::heard(), m_vault_open, developer());
  add_item(std::make_unique<ItemRow>(_("Jukebox"),
                                     fixed(fmt::format(fmt::runtime(_("{} of {} tracks")), heard, museum::catalog().size()),
                                           ColorScheme::Menu::inactive_color),
                                     fmt::format(fmt::runtime(_("{} of {} tracks")), 99, 99), MNID_JUKEBOX, false, 400.0f));
  add_item(std::make_unique<ItemRow>(_("Then and Now"),
                                     fixed(fmt::format(fmt::runtime(_("{} pairs")), museum::pairs().size()),
                                           ColorScheme::Menu::inactive_color),
                                     fmt::format(fmt::runtime(_("{} pairs")), 99), MNID_GALLERY, false, 400.0f));
  add_hl();
  add_back(_("Back"));

  process_action(MenuAction::SELECT);
}

void
MuseumMenu::menu_action(MenuItem& item)
{
  switch (item.get_id())
  {
    case MNID_JUKEBOX:
      MenuManager::instance().push_menu(std::make_unique<JukeboxMenu>(m_vault_open));
      break;
    case MNID_GALLERY:
      MenuManager::instance().push_menu(std::make_unique<GalleryMenu>());
      break;
    default:
      break;
  }
}

JukeboxMenu::JukeboxMenu(bool vault_open) :
  m_vault_open(vault_open)
{
  add_label(_("Jukebox"));
  add_hl();
  add_inactive(_("Hear a track in a level to unlock it."));
  add_hl();

  for (int i = 0; i < museum::GROUP_COUNT; ++i)
  {
    const museum::Group group = static_cast<museum::Group>(i);
    const std::vector<museum::Track> tracks = museum::tracks_in(group);
    const int open = museum::unlocked_count(tracks, museum::heard(), m_vault_open, developer());
    add_item(std::make_unique<ItemRow>(museum::group_name(group),
                                       fixed(fmt::format(fmt::runtime(_("{} of {}")), open, tracks.size()),
                                             open == static_cast<int>(tracks.size()) ? GOLD_COLOR : ColorScheme::Menu::inactive_color),
                                       fmt::format(fmt::runtime(_("{} of {}")), 99, 99), i, false, 300.0f));
  }
  add_hl();
  add_back(_("Back"));

  process_action(MenuAction::SELECT);
}

void
JukeboxMenu::menu_action(MenuItem& item)
{
  const int id = item.get_id();
  if (id >= 0 && id < museum::GROUP_COUNT)
    MenuManager::instance().push_menu(std::make_unique<JukeboxTrackMenu>(static_cast<museum::Group>(id), m_vault_open));
}

JukeboxTrackMenu::JukeboxTrackMenu(museum::Group group, bool vault_open) :
  m_tracks(museum::tracks_in(group)),
  m_vault_open(vault_open)
{
  struct Entry
  {
    museum::Track track;
    museum::Descriptor descriptor;
    std::string title;
  };
  std::vector<Entry> entries;
  for (const museum::Track& track : m_tracks)
  {
    Entry entry{track, museum::load_descriptor(track.key), ""};
    entry.title = museum::display_title(entry.descriptor, track.key);
    entries.push_back(std::move(entry));
  }
  // Tracks the player can play come first, by title; the "???" rows follow.
  auto open_track = [this](const Entry& e) { return museum::is_unlocked(e.track, museum::heard(), m_vault_open, developer()); };
  std::stable_sort(entries.begin(), entries.end(), [&open_track](const Entry& a, const Entry& b) {
    const bool open_a = open_track(a);
    const bool open_b = open_track(b);
    return open_a != open_b ? open_a : (open_a && less_ignoring_case(a.title, b.title));
  });
  m_tracks.clear();

  add_label(museum::group_name(group));
  add_hl();
  add_item(std::make_unique<ItemNowPlaying>());
  add_hl();

  const float max_title = 430.0f * text_scale();
  for (const Entry& entry : entries)
  {
    m_tracks.push_back(entry.track);
    const bool open = museum::is_unlocked(entry.track, museum::heard(), m_vault_open, developer());
    const int id = static_cast<int>(m_tracks.size()) - 1;
    const museum::Track track = entry.track;

    if (open)
    {
      MenuItem& row = add_item(std::make_unique<ItemRow>(
        entry.title,
        [track]() {
          return is_playing(track) ? std::make_pair(std::string(_("Stop")), PLAYING_COLOR)
                                   : std::make_pair(std::string(_("Play")), ColorScheme::Menu::inactive_color);
        },
        _("Stop"), id, false, max_title));
      const std::string composer = museum::composer_text(entry.descriptor.authors);
      row.set_help(composer.empty() ? _("Composer unknown")
                                     : fmt::format(fmt::runtime(_("by {}")), composer));
    }
    else
    {
      auto locked = std::make_unique<ItemRow>(
        "???", fixed("", ColorScheme::Menu::inactive_color), _("Stop"), id, true, max_title);
      locked->set_icon(Surface::from_file("images/engine/menu/lock.png"));
      MenuItem& row = add_item(std::move(locked));
      row.set_help(group == museum::Group::RETRO ? _("Finish the story to open the Retro Vault and unlock the classics.")
                                                  : _("Play a level that uses this track to unlock it."));
    }
  }
  add_hl();
  add_back(_("Back"));

  process_action(MenuAction::SELECT);
}

JukeboxTrackMenu::~JukeboxTrackMenu()
{
  stop_preview();
}

void
JukeboxTrackMenu::menu_action(MenuItem& item)
{
  const int id = item.get_id();
  if (id < 0 || static_cast<size_t>(id) >= m_tracks.size())
    return;
  const museum::Track& track = m_tracks[static_cast<size_t>(id)];
  if (!museum::is_unlocked(track, museum::heard(), m_vault_open, developer()))
    return; // still "???"
  if (is_playing(track))
    stop_preview();
  else
    play_preview(track);
}

GalleryMenu::GalleryMenu() :
  m_page(std::make_shared<int>(0))
{
  add_label(_("Then and Now"));
  add_hl();
  add_item(std::make_unique<ItemPairView>(m_page));
  add_hl();
  add_entry(MNID_NEXT, _("Next"));
  add_entry(MNID_PREVIOUS, _("Previous"));
  add_back(_("Back"));

  // Start on "Next", so Enter turns the page.
  set_active_item_id(MNID_NEXT);
}

void
GalleryMenu::menu_action(MenuItem& item)
{
  const int count = static_cast<int>(museum::pairs().size());
  if (item.get_id() == MNID_NEXT)
    *m_page = (*m_page + 1) % count;
  else if (item.get_id() == MNID_PREVIOUS)
    *m_page = (*m_page + count - 1) % count;
}

void
GalleryMenu::process_action(const MenuAction& action)
{
  // Left and Right turn the page too, so a gamepad needs no trip down to "Next".
  const int count = static_cast<int>(museum::pairs().size());
  if (action == MenuAction::LEFT)
    *m_page = (*m_page + count - 1) % count;
  else if (action == MenuAction::RIGHT)
    *m_page = (*m_page + 1) % count;
  else
    Menu::process_action(action);
}
