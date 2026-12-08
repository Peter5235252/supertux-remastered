//  SuperTux
//  Copyright (C) 2004 Tobas Glaesser <tobi.web@gmx.de>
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

#include "supertux/menu/language_menu.hpp"
#include "addon/addon_manager.hpp"

extern "C" {
#include <findlocale.h>
}
#include "gui/item_action.hpp"
#include "gui/item_toggle.hpp"
#include "gui/menu_item.hpp"
#include "gui/menu_manager.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/resources.hpp"
#include "supertux/menu/menu_storage.hpp"
#include "supertux/title_screen.hpp"
#include "util/gettext.hpp"
#include "video/ttf_font.hpp"

#include <fmt/format.h>
#include <map>

#include "port/web_assets.hpp"
#include "supertux/menu/language_stats.hpp"

enum {
  MNID_LANGUAGE_AUTO_DETECT = 0,
  MNID_LANGUAGE_ENGLISH     = 1,
  MNID_LANGUAGE_SHOW_ALL    = 2,
  MNID_LANGUAGE_NEXT        = 10
};

namespace {

/** Whether the "Show all languages" toggle is on. Kept for the run, not saved. */
bool s_show_all_languages = false;

/** Loaded language-specific fonts, shared by every language (and every menu opening) that
 *  uses the same font file, e.g. cmn, ja and zh. */
std::map<std::string, FontPtr>&
font_cache()
{
  // Intentionally never destroyed: static destructors run after SDL_ttf has shut down.
  static auto* cache = new std::map<std::string, FontPtr>;
  return *cache;
}

/** A font that is only loaded from disk the first time text is measured or drawn with it. */
class LazyFont final : public Font
{
public:
  explicit LazyFont(std::string path) : m_path(std::move(path)) {}

  float get_height() const override { return get().get_height(); }
  float get_text_width(const std::string& text) const override { return get().get_text_width(text); }
  float get_text_height(const std::string& text) const override { return get().get_text_height(text); }
  std::string wrap_to_width(const std::string& text, float width, std::string* overflow) override
  {
    return get().wrap_to_width(text, width, overflow);
  }
  Rectf draw_text(Canvas& canvas, const std::string& text, const Vector& pos,
                  FontAlignment alignment, int layer, const Color& color) override
  {
    return get().draw_text(canvas, text, pos, alignment, layer, color);
  }

private:
  Font& get() const
  {
    if (!m_font)
    {
      auto& cache = font_cache();
      auto it = cache.find(m_path);
      if (it == cache.end())
        it = cache.emplace(m_path, std::make_shared<TTFFont>(m_path, 18, 1.25f, 2, 1)).first;
      m_font = it->second;
    }
    return *m_font;
  }

  std::string m_path;
  mutable FontPtr m_font;
};

} // namespace

LanguageMenu::LanguageMenu() :
  m_languages()
{
  // Sorted set, so the order (and the ids below) is stable.
  for (const auto& lang : g_dictionary_manager->get_languages())
    m_languages.push_back(lang);

  // The browser build fetches translations on demand and the menu reads every
  // one (for the completion percentages): fetch them in parallel, not one by one.
  web_assets::ensure_prefix("locale/");

  rebuild();
}

void
LanguageMenu::rebuild(int keep_active_id)
{
  clear();

  add_label(_("Language"));
  add_hl();
  add_entry(MNID_LANGUAGE_AUTO_DETECT, _("<auto-detect>"));
  add_entry(MNID_LANGUAGE_ENGLISH, "English");

  const tinygettext::Language current = g_dictionary_manager->get_language();
  // Percentages come from a per-run cache, so the .po files are read once, on the first opening.
  int hidden = 0;
  for (size_t i = 0; i < m_languages.size(); ++i)
  {
    const auto& lang = m_languages[i];
    const int percent = language_stats::get_completion(lang.str()).percent();
    if (!language_stats::is_visible(percent, lang == current, s_show_all_languages))
    {
      ++hidden;
      continue;
    }

    // "{language name} ({percent}%)" with the percent as a number placeholder.
    auto& item = add_entry(MNID_LANGUAGE_NEXT + static_cast<int>(i),
                           fmt::format(fmt::runtime(_("{name} ({percent}%)")),
                                       fmt::arg("name", lang.get_localized_name()),
                                       fmt::arg("percent", percent)));
    if (Resources::needs_custom_font(lang))
      item.set_font(std::make_shared<LazyFont>(Resources::get_font_for_locale(lang)));
    else
      item.set_font(Resources::default_font);
  }

  add_hl();
  if (hidden > 0 || s_show_all_languages)
    add_toggle(MNID_LANGUAGE_SHOW_ALL, _("Show all languages"), &s_show_all_languages)
      .set_help(fmt::format(fmt::runtime(_("Languages with less than {percent}% of the game translated are hidden by default")),
                            fmt::arg("percent", language_stats::HIDE_THRESHOLD_PERCENT)));
  add_back(_("Back"));

  if (keep_active_id >= 0)
    set_active_item_id(keep_active_id);
}

void
LanguageMenu::menu_action(MenuItem& item)
{
  if (item.get_id() == MNID_LANGUAGE_SHOW_ALL)
  {
    rebuild(MNID_LANGUAGE_SHOW_ALL);
    return;
  }

  if (item.get_id() == MNID_LANGUAGE_AUTO_DETECT) // auto detect
  {
    FL_Locale *locale;
    FL_FindLocale(&locale);
    tinygettext::Language language = tinygettext::Language::from_spec( locale->lang?locale->lang:"", locale->country?locale->country:"", locale->variant?locale->variant:"");
    FL_FreeLocale(&locale);

    g_dictionary_manager->set_language(language); // set currently detected language
    g_config->locale = ""; // do auto detect every time on startup
    g_config->save();
    MenuManager::instance().clear_menu_stack();
  }
  else if (item.get_id() == MNID_LANGUAGE_ENGLISH) // english
  {
    g_config->locale = "en";
    g_dictionary_manager->set_language(tinygettext::Language::from_name(g_config->locale));
    g_config->save();
    MenuManager::instance().clear_menu_stack();
  }
  else
  {
    const size_t index = static_cast<size_t>(item.get_id() - MNID_LANGUAGE_NEXT);
    if (index < m_languages.size())
    {
      const auto& lang = m_languages[index];
      g_config->locale = lang.str();
      g_dictionary_manager->set_language(lang);
      g_config->save();
    }
  }

  Resources::load();

  if (TitleScreen::current())
    TitleScreen::current()->refresh_copyright_text();

  if (g_dictionary_manager->get_language().get_language() != "en" &&
      !AddonManager::current()->is_addon_installed("language-pack"))
  {
    MenuManager::instance().push_menu(MenuStorage::LANGPACK_AUTO_UPDATE_MENU, true);
  }
  else
  {
    MenuManager::instance().clear_menu_stack();
  }
}
