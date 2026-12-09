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
#include "supertux/achievements.hpp"
#include "supertux/colorscheme.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/resources.hpp"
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

float widest_word(const FontPtr& font, const std::string& text)
{
  float widest = 0.0f;
  size_t start = 0;
  while (start <= text.size())
  {
    size_t end = text.find(' ', start);
    if (end == std::string::npos)
      end = text.size();
    widest = std::max(widest, font->get_text_width(text.substr(start, end - start)));
    start = end + 1;
  }
  return widest;
}

/** A selectable row with text on the left and a value on the right. Selecting it does nothing;
 *  rows are selectable only so the arrow keys can scroll a long menu. */
class ItemRow final : public MenuItem
{
public:
  ItemRow(const std::string& left, const std::string& right, const Color& right_color) :
    MenuItem(left),
    m_right(right),
    m_right_color(right_color)
  {}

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

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool active) override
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
      for (const std::string& line : wrap_lines(small, cell.name, cell_w - 6.0f))
      {
        context.color().draw_text(small, line, Vector(cx, y), ALIGN_CENTER, LAYER_GUI,
                                  active ? g_config->activetextcolor : ColorScheme::Menu::default_color);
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
  }

  int get_width() const override
  {
    return static_cast<int>(cell_width() * static_cast<float>(m_cells.size())) + 16;
  }

  int get_height() const override
  {
    const FontPtr& small = Resources::normal_font;
    return static_cast<int>(4.0f + icon_size() + 9.0f + small->get_height() * static_cast<float>(name_lines() + 2) + 8.0f);
  }

private:
  float icon_size() const { return 44.0f * text_scale(); }

  float cell_width() const
  {
    const FontPtr& small = Resources::normal_font;
    float w = std::max(small->get_text_width(fmt::format(fmt::runtime(_("{} of {}")), 99, 99)),
                       small->get_text_width(_("perfect")));
    for (const Cell& cell : m_cells)
      w = std::max(w, widest_word(small, cell.name));
    return std::max(w + 18.0f, 112.0f * text_scale()); // wide enough for "Revenge in" on one line
  }

  int name_lines() const
  {
    const FontPtr& small = Resources::normal_font;
    size_t lines = 1;
    for (const Cell& cell : m_cells)
      lines = std::max(lines, wrap_lines(small, cell.name, cell_width() - 6.0f).size());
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
  add_item(std::make_unique<ItemShelf>(std::move(cells)))
    .set_help(_("A Tux Doll lights up when every level in that world is perfect."));
  add_hl();

  for (const records::WorldRecord& world : m_data->worlds)
  {
    const records::Summary s = records::summarize(world);
    add_item(std::make_unique<ItemRow>(world_label(world),
                                       fmt::format(fmt::runtime(_("{} of {} solved, {} perfect")), s.solved, s.levels, s.perfect),
                                       s.all_perfect() ? GOLD_COLOR : ColorScheme::Menu::inactive_color))
      .set_help(_("Perfect: every coin, every secret, under the target time."));
  }
  if (m_data->vault_locked)
  {
    add_item(std::make_unique<ItemRow>(m_data->vault_title, _("locked"), ColorScheme::Menu::inactive_color))
      .set_help(_("Finish the story in Story Mode to unlock!"));
  }
  add_hl();

  const records::Summary total = records::summarize(m_data->worlds);
  const std::string counted = _("Counted from the best run of every level you finished.");
  add_item(std::make_unique<ItemRow>(_("Coins collected"), std::to_string(total.coins), ColorScheme::Menu::inactive_color)).set_help(counted);
  add_item(std::make_unique<ItemRow>(_("Secrets found"), std::to_string(total.secrets), ColorScheme::Menu::inactive_color)).set_help(counted);
  add_item(std::make_unique<ItemRow>(_("Tux Dolls found"), std::to_string(total.tuxdolls), ColorScheme::Menu::inactive_color))
    .set_help(_("Collect enough Tux Dolls in Story Mode to open Bonus Island I."));
  add_hl();

  add_entry(MNID_TIMES, _("Best Times"));
  add_entry(MNID_ACHIEVEMENTS,
            fmt::format(fmt::runtime(_("Achievements ({} of {})")), achievements::unlocked_count(), static_cast<int>(achievements::COUNT)));
  add_hl();
  add_back(_("Back"));
}

void
RecordsMenu::menu_action(MenuItem& item)
{
  switch (item.get_id())
  {
    case MNID_TIMES:
      MenuManager::instance().push_menu(std::make_unique<RecordsTimesMenu>(m_data));
      break;
    case MNID_ACHIEVEMENTS:
      MenuManager::instance().push_menu(std::make_unique<AchievementsMenu>());
      break;
    default:
      break;
  }
}

RecordsTimesMenu::RecordsTimesMenu(std::shared_ptr<records::Data> data) :
  m_data(std::move(data))
{
  add_label(_("Best Times"));
  add_hl();
  for (size_t i = 0; i < m_data->worlds.size(); ++i)
    add_entry(static_cast<int>(i), m_data->worlds[i].title);
  add_hl();
  add_back(_("Back"));
}

void
RecordsTimesMenu::menu_action(MenuItem& item)
{
  const int index = item.get_id();
  if (index >= 0 && static_cast<size_t>(index) < m_data->worlds.size())
    MenuManager::instance().push_menu(std::make_unique<RecordsWorldTimesMenu>(m_data->worlds[static_cast<size_t>(index)]));
}

RecordsWorldTimesMenu::RecordsWorldTimesMenu(const records::WorldRecord& world)
{
  add_label(world.title);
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
}

void
RecordsWorldTimesMenu::menu_action(MenuItem&)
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
}

void
AchievementsMenu::menu_action(MenuItem&)
{
}
