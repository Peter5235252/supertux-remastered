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

#include "supertux/menu/records_menu.hpp"

#include <algorithm>
#include <fmt/format.h>

#include "gui/menu_item.hpp"
#include "gui/menu_manager.hpp"
#include "supertux/menu/museum_menu.hpp"
#include "supertux/menu/wardrobe_menu.hpp"
#include "supertux/achievements.hpp"
#include "supertux/colorscheme.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/resources.hpp"
#include "supertux/tux_outfit.hpp"
#include "util/gettext.hpp"
#include "video/surface.hpp"

namespace {

const Color PERFECT_COLOR(0.62f, 1.0f, 0.65f);
const Color GOLD_COLOR(1.0f, 0.85f, 0.3f);

float text_scale() { return static_cast<float>(g_config ? g_config->text_scale : 100) / 100.0f; }

SurfacePtr load_doll() { return Surface::from_file("images/powerups/1up/1up.png"); }

/** Draws the Tux Doll, dimmed to `alpha`. */
void draw_doll(DrawingContext& context, const SurfacePtr& doll, const Rectf& rect, float alpha)
{
  context.push_transform();
  context.set_alpha(alpha);
  context.color().draw_surface_scaled(doll, rect, LAYER_GUI);
  context.pop_transform();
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

/** Splits a short name into at most two lines of similar length at a space ("Bonus / Island I"
 *  rather than "Bonus Island / I"). A name without a space stays whole. */
std::vector<std::string> balanced_lines(const std::string& text)
{
  size_t best = std::string::npos;
  size_t best_gap = text.size();
  for (size_t i = 0; i < text.size(); ++i)
  {
    if (text[i] != ' ')
      continue;
    const size_t gap = i > text.size() / 2 ? i - text.size() / 2 : text.size() / 2 - i;
    if (gap < best_gap)
    {
      best = i;
      best_gap = gap;
    }
  }
  if (best == std::string::npos)
    return {text};
  return {text.substr(0, best), text.substr(best + 1)};
}

/** A row with text on the left and a value on the right. With an id it opens something;
 *  without one it does nothing, and is selectable only so the arrow keys can scroll a long menu. */
class ItemRow final : public MenuItem
{
public:
  ItemRow(const std::string& left, const std::string& right, const Color& right_color, int id = -1,
          bool display_only = false) :
    MenuItem(left, id),
    m_right(right),
    m_right_color(right_color),
    m_display_only(display_only)
  {}

  /** A display-only row is passed over by the arrow keys. */
  bool skippable() const override { return m_display_only; }

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool active) override
  {
    const FontPtr& font = Resources::normal_font;
    const float y = pos.y - font->get_height() / 2.0f;
    context.color().draw_text(font, get_text(), Vector(pos.x + 20.0f, y), ALIGN_LEFT, LAYER_GUI,
                              active ? g_config->activetextcolor : ColorScheme::Menu::default_color);
    context.color().draw_text(font, m_right, Vector(pos.x + static_cast<float>(menu_width) - 20.0f, y),
                              ALIGN_RIGHT, LAYER_GUI, m_right_color);
  }

  int get_width() const override
  {
    const FontPtr& font = Resources::normal_font;
    return static_cast<int>(font->get_text_width(get_text()) + font->get_text_width(m_right)) + 40 + 32;
  }

private:
  std::string m_right;
  Color m_right_color;
  bool m_display_only;
};

/** The Tux Doll shelf: one doll per world, lit when the world is perfect. */
class ItemShelf final : public MenuItem
{
public:
  struct Cell
  {
    std::string name;
    int perfect;
    int total;
  };

  explicit ItemShelf(std::vector<Cell> cells) :
    MenuItem(""),
    m_cells(std::move(cells)),
    m_doll(load_doll())
  {}

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool) override
  {
    const FontPtr& small = Resources::normal_font;
    const float cell_w = cell_width();
    const float icon = icon_size();
    const float left = pos.x + (static_cast<float>(menu_width) - cell_w * static_cast<float>(m_cells.size())) / 2.0f;
    const float top = pos.y - static_cast<float>(get_height()) / 2.0f + 4.0f;

    // The plank the dolls stand on.
    context.color().draw_filled_rect(Rectf(left + 2.0f, top + icon, left + cell_w * static_cast<float>(m_cells.size()) - 2.0f,
                                           top + icon + 5.0f),
                                     Color(0.62f, 0.42f, 0.24f), 2.0f, LAYER_GUI);

    for (size_t i = 0; i < m_cells.size(); ++i)
    {
      const Cell& cell = m_cells[i];
      const bool filled = cell.total > 0 && cell.perfect == cell.total;
      const float cx = left + cell_w * (static_cast<float>(i) + 0.5f);

      draw_doll(context, m_doll, Rectf(cx - icon / 2.0f, top, cx + icon / 2.0f, top + icon), filled ? 1.0f : 0.28f);

      float y = top + icon + 9.0f;
      for (const std::string& line : balanced_lines(cell.name))
      {
        context.color().draw_text(small, line, Vector(cx, y), ALIGN_CENTER, LAYER_GUI,
                                  ColorScheme::Menu::default_color);
        y += small->get_height();
      }
      // Names are padded to the same number of lines so the counts line up in a row.
      y = top + icon + 9.0f + small->get_height() * static_cast<float>(name_lines());
      context.color().draw_text(small, fmt::format(fmt::runtime(_("{} of {}")), cell.perfect, cell.total),
                                Vector(cx, y + 2.0f), ALIGN_CENTER, LAYER_GUI,
                                filled ? GOLD_COLOR : ColorScheme::Menu::inactive_color);
      context.color().draw_text(small, _("perfect"), Vector(cx, y + 2.0f + small->get_height()),
                                ALIGN_CENTER, LAYER_GUI,
                                filled ? GOLD_COLOR : ColorScheme::Menu::inactive_color);
    }

    // What the shelf means, under the dolls.
    const float caption_top = top + static_cast<float>(get_height()) - 4.0f - caption_height() - 4.0f;
    float cy = caption_top;
    for (const std::string& line : caption_lines())
    {
      context.color().draw_text(Resources::normal_font, line, Vector(pos.x + static_cast<float>(menu_width) / 2.0f, cy),
                                ALIGN_CENTER, LAYER_GUI, ColorScheme::Menu::inactive_color);
      cy += Resources::normal_font->get_height();
    }
  }

  int get_width() const override
  {
    return static_cast<int>(cell_width() * static_cast<float>(m_cells.size())) + 16;
  }

  int get_height() const override
  {
    const FontPtr& small = Resources::normal_font;
    return static_cast<int>(4.0f + icon_size() + 9.0f + small->get_height() * static_cast<float>(name_lines() + 2) +
                            6.0f + caption_height() + 8.0f);
  }

private:
  float icon_size() const { return 44.0f * text_scale(); }

  std::vector<std::string> caption_lines() const
  {
    return wrap_lines(Resources::normal_font, _("A doll lights up when its world is perfect."),
                      cell_width() * static_cast<float>(m_cells.size()) - 16.0f);
  }
  float caption_height() const
  {
    return Resources::normal_font->get_height() * static_cast<float>(caption_lines().size());
  }

  float cell_width() const
  {
    const FontPtr& small = Resources::normal_font;
    float w = std::max(small->get_text_width(fmt::format(fmt::runtime(_("{} of {}")), 99, 99)),
                       small->get_text_width(_("perfect")));
    for (const Cell& cell : m_cells)
      for (const std::string& line : balanced_lines(cell.name))
        w = std::max(w, small->get_text_width(line));
    return std::max(w + 12.0f, 96.0f * text_scale());
  }

  int name_lines() const
  {
    size_t lines = 1;
    for (const Cell& cell : m_cells)
      lines = std::max(lines, balanced_lines(cell.name).size());
    return static_cast<int>(lines);
  }

private:
  std::vector<Cell> m_cells;
  SurfacePtr m_doll;
};

/** A level row of the best-times list: title, best time and target time in fixed columns. */
class ItemTimeRow final : public MenuItem
{
public:
  ItemTimeRow(const std::string& title, const std::string& best, const std::string& target,
              bool on_target, bool header) :
    MenuItem(title),
    m_best(best),
    m_target(target),
    m_on_target(on_target),
    m_header(header)
  {}

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool active) override
  {
    const FontPtr& font = Resources::normal_font;
    const float y = pos.y - font->get_height() / 2.0f;
    const float right = pos.x + static_cast<float>(menu_width) - 20.0f;
    const float best_right = right - column_width() - 24.0f;

    const Color base = m_header ? ColorScheme::Menu::label_color
                                : (active ? g_config->activetextcolor : ColorScheme::Menu::default_color);
    context.color().draw_text(font, get_text(), Vector(pos.x + 20.0f, y), ALIGN_LEFT, LAYER_GUI, base);
    context.color().draw_text(font, m_best, Vector(best_right, y), ALIGN_RIGHT, LAYER_GUI,
                              m_header ? base : (m_on_target ? PERFECT_COLOR : base));
    context.color().draw_text(font, m_target, Vector(right, y), ALIGN_RIGHT, LAYER_GUI,
                              m_header ? base : ColorScheme::Menu::inactive_color);
  }

  int get_width() const override
  {
    return static_cast<int>(Resources::normal_font->get_text_width(get_text()) + 2.0f * column_width()) + 40 + 24 + 48;
  }

  /** The column titles are not a row to select. */
  bool skippable() const override { return m_header; }

private:
  static float column_width() { return Resources::normal_font->get_text_width("00:00.00"); }

private:
  std::string m_best;
  std::string m_target;
  bool m_on_target;
  bool m_header;
};

/** An achievement: Tux Doll icon (dim while locked), title and a short description. */
class ItemAchievement final : public MenuItem
{
public:
  ItemAchievement(const std::string& title, const std::string& description, bool unlocked) :
    MenuItem(title),
    m_description(description),
    m_unlocked(unlocked),
    m_doll(load_doll())
  {}

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool active) override
  {
    const FontPtr& font = Resources::normal_font;
    const FontPtr& small = Resources::small_font;
    const float icon = font->get_height() * 1.7f;
    const float top = pos.y - static_cast<float>(get_height()) / 2.0f;
    const float left = pos.x + 16.0f;

    draw_doll(context, m_doll, Rectf(left, pos.y - icon / 2.0f, left + icon, pos.y + icon / 2.0f), m_unlocked ? 1.0f : 0.28f);

    const std::vector<std::string> lines = wrap_lines(small, m_description, wrap_width());
    const float block = font->get_height() + 2.0f + small->get_height() * static_cast<float>(lines.size());
    float y = top + (static_cast<float>(get_height()) - block) / 2.0f;
    const float x = left + icon + 12.0f;
    context.color().draw_text(font, get_text(), Vector(x, y), ALIGN_LEFT, LAYER_GUI,
                              m_unlocked ? (active ? g_config->activetextcolor : GOLD_COLOR)
                                         : ColorScheme::Menu::inactive_color);
    y += font->get_height() + 2.0f;
    for (const std::string& line : lines)
    {
      context.color().draw_text(small, line, Vector(x, y), ALIGN_LEFT, LAYER_GUI,
                                m_unlocked ? ColorScheme::Menu::default_color : ColorScheme::Menu::inactive_color);
      y += small->get_height();
    }
    (void)menu_width;
  }

  int get_width() const override
  {
    return static_cast<int>(16.0f + Resources::normal_font->get_height() * 1.7f + 12.0f + wrap_width() + 20.0f);
  }

  int get_height() const override
  {
    const FontPtr& font = Resources::normal_font;
    const FontPtr& small = Resources::small_font;
    const size_t lines = wrap_lines(small, m_description, wrap_width()).size();
    const float text = font->get_height() + 2.0f + small->get_height() * static_cast<float>(lines);
    return static_cast<int>(std::max(font->get_height() * 1.7f, text) + 12.0f);
  }

private:
  static float wrap_width() { return 420.0f * text_scale(); }

private:
  std::string m_description;
  bool m_unlocked;
  SurfacePtr m_doll;
};

std::string world_label(const records::WorldRecord& world) { return world.title; }

std::string solved_text(const records::Summary& s)
{
  return fmt::format(fmt::runtime(_("{} of {} solved")), s.solved, s.levels);
}

} // namespace

RecordsMenu::RecordsMenu() :
  m_data(std::make_shared<records::Data>(records::load()))
{
  // Progress from before this build (or another run) unlocks its achievements now.
  achievements::reconcile(*m_data);

  add_label(_("Records"));
  add_hl();

  std::vector<ItemShelf::Cell> cells;
  for (const records::WorldRecord& world : m_data->worlds)
  {
    const records::Summary s = records::summarize(world);
    cells.push_back({world_label(world), s.perfect, s.levels});
  }
  add_item(std::make_unique<ItemShelf>(std::move(cells)));
  add_hl();

  // One row per world, each opening that world's details and best times.
  for (size_t i = 0; i < m_data->worlds.size(); ++i)
  {
    const records::WorldRecord& world = m_data->worlds[i];
    const records::Summary s = records::summarize(world);
    add_item(std::make_unique<ItemRow>(world_label(world), solved_text(s),
                                       s.all_perfect() ? GOLD_COLOR : ColorScheme::Menu::inactive_color,
                                       static_cast<int>(i)));
  }
  if (m_data->vault_locked)
  {
    // Not a row to open: the Retro Vault shows up here once the story has opened it.
    add_item(std::make_unique<ItemRow>(m_data->vault_title, _("Finish the story to unlock"), ColorScheme::Menu::inactive_color, -1, true));
  }

  for (const std::string& title : m_data->locked_titles)
    add_item(std::make_unique<ItemRow>(title, _("Finish the story to unlock"), ColorScheme::Menu::inactive_color, -1, true));

  const records::Summary total = records::summarize(m_data->worlds);
  add_hl();
  add_item(std::make_unique<ItemRow>(_("Collected"),
                                     fmt::format(fmt::runtime(_("{} coins, {} secrets, {} Tux Dolls")),
                                                 total.coins, total.secrets, m_data->tuxdolls),
                                     ColorScheme::Menu::inactive_color, -1, true));
  add_entry(MNID_MUSEUM, _("Museum"));
  add_entry(MNID_WARDROBE, fmt::format(fmt::runtime(_("Wardrobe ({} of {} colors)")), outfit::unlocked_count(),
                                       static_cast<int>(outfit::colors().size())));
  add_entry(MNID_ACHIEVEMENTS,
            fmt::format(fmt::runtime(_("Achievements ({} of {})")), achievements::unlocked_count(), static_cast<int>(achievements::COUNT)));
  add_hl();
  add_back(_("Back"));

  // Start at the top, even when the menu is taller than the screen (large text).
  process_action(MenuAction::SELECT);
}

void
RecordsMenu::menu_action(MenuItem& item)
{
  const int id = item.get_id();
  if (id == MNID_ACHIEVEMENTS)
    MenuManager::instance().push_menu(std::make_unique<AchievementsMenu>());
  else if (id == MNID_WARDROBE)
    MenuManager::instance().push_menu(std::make_unique<WardrobeMenu>());
  else if (id == MNID_MUSEUM)
    MenuManager::instance().push_menu(std::make_unique<MuseumMenu>(!m_data->vault_locked));
  else if (id >= 0 && static_cast<size_t>(id) < m_data->worlds.size())
    MenuManager::instance().push_menu(std::make_unique<RecordsWorldMenu>(m_data->worlds[static_cast<size_t>(id)]));
}

RecordsWorldMenu::RecordsWorldMenu(const records::WorldRecord& world)
{
  add_label(world.title);
  add_hl();

  const records::Summary s = records::summarize(world);
  add_item(std::make_unique<ItemRow>(_("Solved"),
                                     fmt::format(fmt::runtime(_("{} of {} solved, {} perfect")), s.solved, s.levels, s.perfect),
                                     s.all_perfect() ? GOLD_COLOR : ColorScheme::Menu::inactive_color));
  add_item(std::make_unique<ItemRow>(_("Collected"),
                                     fmt::format(fmt::runtime(_("{} coins, {} secrets, {} Tux Dolls")),
                                                 s.coins, s.secrets, s.tuxdolls),
                                     ColorScheme::Menu::inactive_color));
  add_hl();

  int finished = 0;
  int waiting = 0;
  for (const records::LevelRecord& level : world.levels)
  {
    if (level.cutscene)
      continue;
    if (level.solved)
      ++finished;
    else
      ++waiting;
  }

  if (finished > 0)
  {
    add_item(std::make_unique<ItemTimeRow>(_("Level"), _("Best"), _("Target"), false, true));
    for (const records::LevelRecord& level : world.levels)
    {
      if (level.cutscene || !level.solved)
        continue;
      const bool on_target = level.target_time > 0.0f && level.time > 0.0f && level.time <= level.target_time;
      add_item(std::make_unique<ItemTimeRow>(level.title.empty() ? level.file : level.title,
                                             records::time_text(level.time),
                                             level.target_time > 0.0f ? records::time_text(level.target_time) : "-",
                                             on_target, false));
    }
  }
  else
  {
    add_inactive(_("No finished levels here yet. Go set a record!"));
  }

  if (waiting > 0 && finished > 0)
  {
    add_inactive(fmt::format(fmt::runtime(__("{} more level is waiting for you.", "{} more levels are waiting for you.", waiting)), waiting));
  }

  add_hl();
  add_back(_("Back"));

  process_action(MenuAction::SELECT); // start at the top
}

void
RecordsWorldMenu::menu_action(MenuItem&)
{
}

AchievementsMenu::AchievementsMenu()
{
  add_label(_("Achievements"));
  add_hl();
  for (int i = 0; i < achievements::COUNT; ++i)
  {
    const achievements::Id id = static_cast<achievements::Id>(i);
    const achievements::Definition def = achievements::definition(id);
    if (achievements::is_unlocked(id))
      add_item(std::make_unique<ItemAchievement>(def.title, def.description, true));
    else
      add_item(std::make_unique<ItemAchievement>("???", def.hint, false));
  }
  add_hl();
  add_back(_("Back"));

  process_action(MenuAction::SELECT); // start at the top
}

void
AchievementsMenu::menu_action(MenuItem&)
{
}
