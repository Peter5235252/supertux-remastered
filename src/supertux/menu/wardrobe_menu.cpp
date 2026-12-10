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

#include "supertux/menu/wardrobe_menu.hpp"

#include <algorithm>
#include <cmath>

#include "audio/sound_manager.hpp"
#include "gui/item_stringselect.hpp"
#include "gui/menu_item.hpp"
#include "object/tux_hat.hpp"
#include "sprite/sprite.hpp"
#include "sprite/sprite_manager.hpp"
#include "supertux/colorscheme.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/resources.hpp"
#include "supertux/tux_outfit.hpp"
#include "util/gettext.hpp"
#include "video/drawing_context.hpp"

namespace {

bool high_contrast() { return g_config && g_config->high_contrast_hud; }

/** Text that is dimmed in the normal look and stays at full strength with High Contrast. */
Color quiet_color() { return high_contrast() ? ColorScheme::Menu::default_color : ColorScheme::Menu::inactive_color; }

/** A swatch of the color a recolor gives the body (the Classic swatch is the original's dark gray). */
Color swatch_color(const Recolor& recolor)
{
  if (recolor.is_identity())
    return Color(0.22f, 0.22f, 0.26f);
  // Same lift the sprite gets: the body art is dark, so show a mid-bright version of the hue.
  const float h = static_cast<float>(recolor.hue) / 60.0f;
  const float s = std::min(1.0f, static_cast<float>(recolor.saturation) / 1000.0f);
  const float v = recolor.saturation == 0 ? 0.18f : 0.62f;
  const float c = v * s;
  const float x = c * (1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f));
  const float m = v - c;
  float r = 0, g = 0, b = 0;
  switch (static_cast<int>(h))
  {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
  }
  return Color(r + m, g + m, b + m);
}

/** Tux as he is dressed right now, drawn at twice his size. */
class ItemTuxPreview final : public MenuItem
{
public:
  ItemTuxPreview() :
    MenuItem(""),
    m_sprite(),
    m_sprite_file(),
    m_hat()
  {}

  bool skippable() const override { return true; }

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool) override
  {
    const std::string file = outfit::tux_sprite_file(outfit::current_color());
    if (!m_sprite || file != m_sprite_file)
    {
      m_sprite = SpriteManager::current()->create(file);
      m_sprite->set_action("big-stand-right");
      m_sprite_file = file;
    }
    if (!m_hat)
      m_hat = std::make_unique<TuxHat>();

    const float scale = preview_scale();
    const float w = static_cast<float>(m_sprite->get_width()) * scale;
    const float h = static_cast<float>(m_sprite->get_height()) * scale;
    // The frame is taller than Tux (his feet are near the bottom edge): keep it centered on the row.
    const Rectf frame(Vector(std::floor(pos.x + (static_cast<float>(menu_width) - w) / 2.0f), std::floor(pos.y - h / 2.0f)),
                      Sizef(w, h));
    m_sprite->draw_scaled(context.color(), frame, LAYER_GUI);
    if (outfit::hat_worn_now())
      m_hat->draw_scaled(context.color(), *m_sprite, frame, LAYER_GUI + 1);
  }

  int get_width() const override { return 160; }
  int get_height() const override
  {
    return static_cast<int>(64.0f + (preview_scale() - 1.0f) * 104.0f);
  }

  // Larger text makes every other row taller, so the preview shrinks to keep the whole menu on screen.
  static float preview_scale()
  {
    const float text = g_config ? static_cast<float>(g_config->text_scale) / 100.0f : 1.0f;
    return 2.0f - 2.0f * (std::max(1.0f, std::min(text, 1.5f)) - 1.0f);
  }

private:
  SpritePtr m_sprite;
  std::string m_sprite_file;
  std::unique_ptr<TuxHat> m_hat;
};

/** One color: a swatch, its name (or "???" while locked) and whether it is worn. */
class ItemColorRow final : public MenuItem
{
public:
  ItemColorRow(const outfit::ColorDef& color, int id) :
    MenuItem(outfit::is_unlocked(color) ? outfit::color_name(color) : "???", id),
    m_color(color),
    m_unlocked(outfit::is_unlocked(color))
  {
    set_help(m_unlocked ? outfit::color_quip(color)
                        : _("Locked. Hint: ") + outfit::color_unlock_hint(color));
  }

  bool worn() const { return m_unlocked && std::string(m_color.key) == outfit::current_color().key; }

  void draw(DrawingContext& context, const Vector& pos, int menu_width, bool active) override
  {
    const FontPtr& font = Resources::normal_font;
    const float y = pos.y - font->get_height() / 2.0f;
    const float box = font->get_height() * 0.8f;
    const Color text_color = active ? g_config->activetextcolor : (m_unlocked ? ColorScheme::Menu::default_color : quiet_color());

    const Rectf swatch(pos.x + 20.0f, pos.y - box / 2.0f, pos.x + 20.0f + box, pos.y + box / 2.0f);
    if (m_unlocked)
    {
      context.color().draw_filled_rect(swatch.grown(1.0f), Color(1.0f, 1.0f, 1.0f, 0.85f), 3.0f, LAYER_GUI);
      context.color().draw_filled_rect(swatch, swatch_color(m_color.recolor), 2.0f, LAYER_GUI + 1);
    }
    else
    {
      context.color().draw_filled_rect(swatch, Color(0.3f, 0.3f, 0.35f, 0.6f), 2.0f, LAYER_GUI);
    }

    context.color().draw_text(font, get_text(), Vector(swatch.get_right() + 10.0f, y), ALIGN_LEFT, LAYER_GUI, text_color);
    const std::string status = worn() ? _("Worn") : (m_unlocked ? "" : _("Locked"));
    if (!status.empty())
      context.color().draw_text(font, status, Vector(pos.x + static_cast<float>(menu_width) - 20.0f, y), ALIGN_RIGHT, LAYER_GUI,
                                worn() ? Color(0.62f, 1.0f, 0.65f) : quiet_color());
  }

  int get_width() const override
  {
    const FontPtr& font = Resources::normal_font;
    return static_cast<int>(font->get_text_width(get_text()) + font->get_text_width(_("Locked")) + font->get_height() * 0.8f) + 70;
  }

  bool unlocked() const { return m_unlocked; }
  const outfit::ColorDef& color() const { return m_color; }

private:
  const outfit::ColorDef& m_color;
  bool m_unlocked;
};

} // namespace

WardrobeMenu::WardrobeMenu() :
  m_hat_selection(static_cast<int>(outfit::current_hat_setting()))
{
  add_label(_("Wardrobe"));
  add_hl();

  add_item(std::make_unique<ItemTuxPreview>());
  add_hl();

  add_string_select(MNID_HAT, _("Santa Hat"), &m_hat_selection,
                    {_("Auto (December)"), _("Always"), _("Never")})
    .set_help(_("Auto wears the hat from December 6th to 31st, just like the title screen."));
  add_hl();

  const auto& palette = outfit::colors();
  for (size_t i = 0; i < palette.size(); ++i)
    add_item(std::make_unique<ItemColorRow>(palette[i], MNID_COLOR_BASE + static_cast<int>(i)));
  add_hl();
  add_back(_("Back"));
}

void
WardrobeMenu::menu_action(MenuItem& item)
{
  const int id = item.get_id();
  if (id == MNID_HAT)
  {
    outfit::set_hat_setting(static_cast<outfit::HatSetting>(std::clamp(m_hat_selection, 0, outfit::HAT_SETTING_COUNT - 1)));
  }
  else if (id >= MNID_COLOR_BASE)
  {
    auto& row = static_cast<ItemColorRow&>(item);
    if (row.unlocked())
      outfit::set_color(row.color().key);
    else if (SoundManager* sound = SoundManager::current())
      sound->play("sounds/locked.ogg");
  }
}
