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

#include "supertux/achievements.hpp"

#include <algorithm>
#include <deque>
#include <fmt/format.h>

#include "editor/editor.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/hud_text.hpp"
#include "supertux/resources.hpp"
#include "util/gettext.hpp"
#include "util/reader_collection.hpp"
#include "util/reader_mapping.hpp"
#include "util/reader_object.hpp"
#include "util/writer.hpp"
#include "video/drawing_context.hpp"
#include "video/surface.hpp"

namespace achievements {

namespace {

const char* const KEYS[COUNT] = {
  "beat_yeti",
  "beat_ghost_tree",
  "finish_story",
  "icy_secrets",
  "perfect_level",
  "perfect_world",
  "coin_hoarder",
  "backflip",
  "buttjumps",
  "hitless",
  "vault_visitor",
  "vault_finished",
  "fishcrumbs",
  "menagerie_finished",
};

bool level_solved(const std::vector<records::WorldRecord>& worlds, const char* world, const char* file)
{
  const records::WorldRecord* w = records::find_world(worlds, world);
  if (!w)
    return false;
  const records::LevelRecord* level = records::find_level(*w, file);
  return level && level->solved;
}

} // namespace

const char*
key(Id id)
{
  return id >= 0 && id < COUNT ? KEYS[id] : "";
}

std::optional<Id>
id_from_key(const std::string& k)
{
  for (int i = 0; i < COUNT; ++i)
    if (k == KEYS[i])
      return static_cast<Id>(i);
  return std::nullopt;
}

bool
is_met(Id id, const Progress& p)
{
  switch (id)
  {
    case BEAT_YETI: return p.beat_yeti;
    case BEAT_GHOST_TREE: return p.beat_ghost_tree;
    case FINISH_STORY: return p.finished_story;
    case ICY_SECRETS: return p.all_icy_secrets;
    case PERFECT_LEVEL: return p.perfect_level;
    case PERFECT_WORLD: return p.perfected_world;
    case COIN_HOARDER: return p.counters.coins >= COIN_GOAL;
    case BACKFLIP: return p.counters.backflips >= 1;
    case BUTTJUMPS: return p.counters.buttjumps >= BUTTJUMP_GOAL;
    case HITLESS: return p.counters.hitless_levels >= 1;
    case VAULT_VISITOR: return p.entered_vault;
    case VAULT_FINISHED: return p.finished_vault;
    case FISHCRUMBS: return p.found_fishcrumbs;
    case MENAGERIE_FINISHED: return p.finished_menagerie;
    case COUNT: break;
  }
  return false;
}

Progress
progress_from_records(const std::vector<records::WorldRecord>& worlds, const Counters& counters)
{
  Progress p;
  p.counters = counters;

  p.beat_yeti = level_solved(worlds, "world1", "yeti_boss.stl");
  p.beat_ghost_tree = level_solved(worlds, "world2", "ghosttree_boss.stl");
  p.finished_story = level_solved(worlds, "world3", "nolok_finale.stl");
  p.found_fishcrumbs = level_solved(worlds, "world3", "midway_note.stl");

  if (const records::WorldRecord* icy = records::find_world(worlds, "world1"))
  {
    // Every real level solved, and in each the final run found all its secrets.
    bool any_secrets = false;
    bool all_found = true;
    int levels = 0;
    for (const records::LevelRecord& level : icy->levels)
    {
      if (level.cutscene)
        continue;
      ++levels;
      if (!level.solved || level.secrets < level.total_secrets)
        all_found = false;
      if (level.total_secrets > 0)
        any_secrets = true;
    }
    p.all_icy_secrets = levels > 0 && any_secrets && all_found;
  }

  for (const records::WorldRecord& world : worlds)
  {
    for (const records::LevelRecord& level : world.levels)
      if (records::is_meaningful_perfect(level))
        p.perfect_level = true;
    if (records::summarize(world).all_perfect())
      p.perfected_world = true;
  }

  if (const records::WorldRecord* vault = records::find_world(worlds, "retro_vault"))
  {
    for (const records::LevelRecord& level : vault->levels)
      if (level.solved)
        p.entered_vault = true;
    const records::Summary s = records::summarize(*vault);
    p.finished_vault = s.levels > 0 && s.solved == s.levels;
  }

  if (const records::WorldRecord* zoo = records::find_world(worlds, "menagerie"))
  {
    const records::Summary s = records::summarize(*zoo);
    p.finished_menagerie = s.levels > 0 && s.solved == s.levels;
  }

  p.counters.coins = std::max(counters.coins, records::summarize(worlds).coins);
  return p;
}

std::vector<Id>
unlock_new(ProfileData& data, const Progress& progress)
{
  std::vector<Id> added;
  for (int i = 0; i < COUNT; ++i)
  {
    const Id id = static_cast<Id>(i);
    if (data.unlocked.count(key(id)) == 0 && is_met(id, progress))
    {
      data.unlocked.insert(key(id));
      added.push_back(id);
    }
  }
  return added;
}

Definition
definition(Id id)
{
  Definition d;
  d.id = id;
  switch (id)
  {
    case BEAT_YETI:
      d.title = _("Yeti or Not");
      d.description = _("Beat the Yeti and send him back to his snowdrift.");
      d.hint = _("A big, hairy fellow is hogging the road in Icy Island.");
      break;
    case BEAT_GHOST_TREE:
      d.title = _("Leaf It to Tux");
      d.description = _("Beat the Ghost Tree. It was barking up the wrong penguin.");
      d.hint = _("Something spooky grows deep in the Rooted Forest.");
      break;
    case FINISH_STORY:
      d.title = _("The End... For Now");
      d.description = _("Finish the story. Nolok got away, but Penny is safe.");
      d.hint = _("Follow the trail all the way through the tropics.");
      break;
    case ICY_SECRETS:
      d.title = _("Snow Business");
      d.description = _("Find every secret in Icy Island. Nothing gets past those flippers.");
      d.hint = _("Icy Island hides more than snow. Keep your eyes open.");
      break;
    case PERFECT_LEVEL:
      d.title = _("Picture Perfect");
      d.description = _("Perfect a level: every coin, every secret, and on time.");
      d.hint = _("Finish a level without leaving anything behind.");
      break;
    case PERFECT_WORLD:
      d.title = _("Shelf Life");
      d.description = _("Perfect every level of a world and a Tux Doll takes a bow on the shelf.");
      d.hint = _("A very tidy penguin earns a spot on the shelf.");
      break;
    case COIN_HOARDER:
      d.title = _("Penguin of Means");
      d.description = _("Collect 1000 coins across your best runs. Tux has no idea what to spend them on.");
      d.hint = _("Shiny things add up, one at a time.");
      break;
    case BACKFLIP:
      d.title = _("Flip Out");
      d.description = _("Do a backflip. Show-off.");
      d.hint = _("Duck, then jump. Gravity will forgive you.");
      break;
    case BUTTJUMPS:
      d.title = _("Bottoms Up");
      d.description = _("Buttjump on 50 baddies. It is what the tail is for.");
      d.hint = _("Jump, then come down hard on something grumpy.");
      break;
    case HITLESS:
      d.title = _("Not a Scratch");
      d.description = _("Finish a level without being hit. Even the snowballs are impressed.");
      d.hint = _("Be so careful that nothing can touch you.");
      break;
    case VAULT_VISITOR:
      d.title = _("Down Memory Lane");
      d.description = _("Step inside the Retro Vault and dust off the old tunes.");
      d.hint = _("A bonus world opens for those who finish the story.");
      break;
    case VAULT_FINISHED:
      d.title = _("Back in the Day");
      d.description = _("Finish every level in the Retro Vault. Those were the days.");
      d.hint = _("Finish what the old days started.");
      break;
    case FISHCRUMBS:
      d.title = _("Smells Fishy");
      d.description = _("Find Penny's fishcrumbs in the tropics. Clever girl.");
      d.hint = _("Look for something fishy in the jungle.");
      break;
    case MENAGERIE_FINISHED:
      d.title = _("Meet the Creatures");
      d.description = _("Finish every level in Nolok's Menagerie. Say hi to the shy ones.");
      d.hint = _("A second bonus world opens for those who finish the story.");
      break;
    case COUNT:
      break;
  }
  return d;
}

void
read_store(const ReaderCollection& section, Store& store)
{
  for (const auto& node : section.get_objects())
  {
    if (node.get_name() != "profile")
      continue;
    auto mapping = node.get_mapping();
    int id = 0;
    if (!mapping.get("id", id))
      continue;

    ProfileData data;
    std::vector<std::string> unlocked;
    mapping.get("unlocked", unlocked);
    for (const std::string& k : unlocked)
      data.unlocked.insert(k); // keys this version does not know are kept for a newer one
    mapping.get("coins", data.counters.coins);
    mapping.get("buttjumps", data.counters.buttjumps);
    mapping.get("backflips", data.counters.backflips);
    mapping.get("hitless", data.counters.hitless_levels);
    store[id] = std::move(data);
  }
}

void
write_store(Writer& writer, const Store& store)
{
  for (const auto& [profile, data] : store)
  {
    if (data.unlocked.empty() && data.counters.coins == 0 && data.counters.buttjumps == 0 &&
        data.counters.backflips == 0 && data.counters.hitless_levels == 0)
      continue;
    writer.start_list("profile");
    writer.write("id", profile);
    writer.write("unlocked", std::vector<std::string>(data.unlocked.begin(), data.unlocked.end()));
    writer.write("coins", data.counters.coins);
    writer.write("buttjumps", data.counters.buttjumps);
    writer.write("backflips", data.counters.backflips);
    writer.write("hitless", data.counters.hitless_levels);
    writer.end_list("profile");
  }
}

// ---------------------------------------------------------------------------
// Runtime

namespace {

bool s_hit_this_level = false;
bool s_saving = true;

struct Toast
{
  std::string head;
  std::string title;
};
std::deque<Toast> s_toasts;
SurfacePtr s_doll;
float s_toast_start = -1.0f; // real time the front toast appeared, negative when not yet shown

ProfileData s_scratch; // used when there is no config (unit tests)

bool enabled()
{
  return g_config != nullptr && !Editor::is_active();
}

/** Unlocks what `progress` now satisfies; queues a toast for each and saves the config. */
void apply(const Progress& progress)
{
  const std::vector<Id> added = unlock_new(current(), progress);
  if (added.size() > 2)
  {
    // Old progress catching up (a save from before achievements): one toast, not a parade.
    s_toasts.push_back({_("Achievements unlocked!"),
                        fmt::format(fmt::runtime(_("{} earned along the way")), added.size())});
  }
  else
  {
    for (Id id : added)
      s_toasts.push_back({_("Achievement unlocked!"), definition(id).title});
  }
  if (!added.empty() && s_saving)
    g_config->save();
}

} // namespace

void
set_saving_enabled(bool enabled)
{
  s_saving = enabled;
}

ProfileData&
current()
{
  return g_config ? g_config->achievements[g_config->profile] : s_scratch;
}

bool
is_unlocked(Id id)
{
  return current().unlocked.count(key(id)) != 0;
}

int
unlocked_count()
{
  int n = 0;
  for (int i = 0; i < COUNT; ++i)
    if (is_unlocked(static_cast<Id>(i)))
      ++n;
  return n;
}

void
note_level_started()
{
  s_hit_this_level = false;
}

void
note_player_hit()
{
  s_hit_this_level = true;
}

void
note_backflip()
{
  if (!enabled())
    return;
  ++current().counters.backflips;
  apply(progress_from_records({}, current().counters));
}

void
note_buttjump_bounce()
{
  if (!enabled())
    return;
  ++current().counters.buttjumps;
  // Nothing can unlock before the goal; skip the work (and config saves) until then.
  if (current().counters.buttjumps >= BUTTJUMP_GOAL)
    apply(progress_from_records({}, current().counters));
}

void
note_worldmap_level_finished(const std::string& worldmap_file,
                             const std::vector<records::LevelRecord>& levels,
                             int coin_gain, float play_time)
{
  if (!enabled())
    return;

  Counters& counters = current().counters;
  counters.coins += std::max(0, coin_gain);
  if (!s_hit_this_level && play_time >= MIN_HITLESS_SECONDS)
    ++counters.hitless_levels;

  records::WorldRecord world;
  world.id = records::world_id_from_worldmap(worldmap_file);
  world.levels = levels;
  apply(progress_from_records({world}, counters));
  // Save the counters even when nothing unlocked: the level end is a calm moment.
  if (s_saving)
    g_config->save();
}

void
reconcile(const records::Data& data)
{
  if (!enabled())
    return;
  Counters& counters = current().counters;
  const Progress progress = progress_from_records(data.worlds, counters);
  counters.coins = progress.counters.coins;
  apply(progress);
}

// ---------------------------------------------------------------------------
// Toast

std::vector<std::string>
pending_toast_titles()
{
  std::vector<std::string> titles;
  for (const Toast& t : s_toasts)
    titles.push_back(t.title);
  return titles;
}

void
clear_toasts()
{
  s_toasts.clear();
  s_toast_start = -1.0f;
  s_doll.reset();
}

void
draw_toast(DrawingContext& context, float now)
{
  if (s_toasts.empty())
    return;
  if (s_toast_start < 0.0f)
    s_toast_start = now;

  const bool still = g_config && g_config->reduce_flashes; // no sliding, appears and disappears in place
  const bool slow = g_config && g_config->captions;         // linger a little longer for slower readers
  const float slide = still ? 0.0f : 0.35f;
  const float hold = slow ? 7.0f : 4.5f;
  const float elapsed = now - s_toast_start;
  if (elapsed >= slide + hold + slide)
  {
    s_toasts.pop_front();
    s_toast_start = -1.0f;
    if (s_toasts.empty())
      s_doll.reset(); // do not hold the texture while nothing is shown
    return;
  }

  const FontPtr& title_font = Resources::normal_font;
  const FontPtr& head_font = Resources::small_font;
  const std::string& head = s_toasts.front().head;
  const std::string& title = s_toasts.front().title;

  const float icon = title_font->get_height() * 1.6f;
  const float pad = 10.0f;
  const float text_w = std::max(head_font->get_text_width(head), title_font->get_text_width(title));
  const float text_h = head_font->get_height() + 2.0f + title_font->get_height();
  const float box_w = pad + icon + pad + text_w + pad;
  const float box_h = std::max(icon, text_h) + 2.0f * pad;
  const float margin = 10.0f;

  // Slide down from above the screen, hold, slide back up.
  float offset = 0.0f;
  if (slide > 0.0f)
  {
    if (elapsed < slide)
      offset = (1.0f - elapsed / slide);
    else if (elapsed > slide + hold)
      offset = (elapsed - slide - hold) / slide;
    offset = -offset * (box_h + margin);
  }

  const float left = (static_cast<float>(context.get_width()) - box_w) / 2.0f;
  const float top = margin + offset;
  const bool strong = g_config && g_config->high_contrast_hud;
  const int layer = LAYER_GUI + 30;

  context.color().draw_filled_rect(Rectf(left - 2.0f, top - 2.0f, left + box_w + 2.0f, top + box_h + 2.0f),
                                   Color(1.0f, 1.0f, 1.0f, strong ? 1.0f : 0.55f), 10.0f, layer);
  context.color().draw_filled_rect(Rectf(left, top, left + box_w, top + box_h),
                                   Color(0.05f, 0.08f, 0.14f, strong ? 0.97f : 0.86f), 8.0f, layer + 1);

  if (!s_doll)
    s_doll = Surface::from_file("images/powerups/1up/1up.png");
  context.color().draw_surface_scaled(s_doll, Rectf(left + pad, top + (box_h - icon) / 2.0f,
                                                  left + pad + icon, top + (box_h + icon) / 2.0f), layer + 2);

  const float text_left = left + pad + icon + pad;
  const float text_top = top + (box_h - text_h) / 2.0f;
  hud::draw_text(context, head_font, head, Vector(text_left, text_top), ALIGN_LEFT, layer + 2,
                 Color(0.75f, 0.9f, 1.0f));
  hud::draw_text(context, title_font, title, Vector(text_left, text_top + head_font->get_height() + 2.0f),
                 ALIGN_LEFT, layer + 2, Color(1.0f, 1.0f, 1.0f));
}

} // namespace achievements
