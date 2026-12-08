//  SuperTux
//  Copyright (C) 2014 Ingo Ruhnke <grumbel@gmail.com>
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

#include "control/joystick_manager.hpp"

#include <algorithm>

#include "control/control_names.hpp"
#include "control/input_manager.hpp"
#include "control/joystick_config.hpp"
#include "gui/dialog.hpp"
#include "gui/menu_manager.hpp"
#include "object/player.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/game_session.hpp"
#include "supertux/savegame.hpp"
#include "util/gettext.hpp"
#include "util/log.hpp"

#include <fmt/format.h>

/** Bindings are saved without a device id, so they are always stored and looked
    up under this one, whichever device (SDL instance id) produced the event. */
static constexpr JoystickConfig::JoystickID CONFIG_JOY_ID = 0;

JoystickManager::JoystickManager(InputManager* parent_,
                                 JoystickConfig& joystick_config) :
  parent(parent_),
  m_joystick_config(joystick_config),
  min_joybuttons(),
  max_joybuttons(),
  max_joyaxis(),
  max_joyhats(),
  hat_state(0),
  wait_for_joystick(-1),
  joysticks()
{
}

JoystickManager::~JoystickManager()
{
  for (auto& joy : joysticks)
  {
    SDL_CloseJoystick(joy.first);
  }
}

void
JoystickManager::on_joystick_added(int joystick_index)
{
  log_debug << "on_joystick_added(): " << joystick_index << std::endl;

  if (!parent->can_add_user())
    return;

  SDL_Joystick* joystick = SDL_OpenJoystick(joystick_index);
  if (!joystick)
  {
    log_warning << "failed to open joystick: " << joystick_index
                << ": " << SDL_GetError() << std::endl;
    SDL_ClearError();
  }
  else
  {
    joysticks[joystick] = -1;

    if (min_joybuttons < 0 || SDL_GetNumJoystickButtons(joystick) < min_joybuttons)
      min_joybuttons = SDL_GetNumJoystickButtons(joystick);

    if (SDL_GetNumJoystickButtons(joystick) > max_joybuttons)
      max_joybuttons = SDL_GetNumJoystickButtons(joystick);

    if (SDL_GetNumJoystickAxes(joystick) > max_joyaxis)
      max_joyaxis = SDL_GetNumJoystickAxes(joystick);

    if (SDL_GetNumJoystickHats(joystick) > max_joyhats)
      max_joyhats = SDL_GetNumJoystickHats(joystick);

    if (!parent->m_use_game_controller && g_config->multiplayer_auto_manage_players)
    {
      int id = parent->get_num_users();
      for (int i = 0; i < parent->get_num_users(); i++)
      {
        if (!parent->has_corresponsing_controller(i) && !parent->m_uses_keyboard[i])
        {
          id = i;
          break;
        }
      }

      if (id == parent->get_num_users())
        parent->push_user();

      joysticks[joystick] = id;

      if (GameSession::current() && !GameSession::current()->get_savegame().is_title_screen() && id != 0)
      {
        GameSession::current()->on_player_added(id);
      }
    }
  }
}

void
JoystickManager::on_joystick_removed(int instance_id)
{
  log_debug << "on_joystick_removed: " << static_cast<int>(instance_id) << std::endl;

  auto it = std::find_if(joysticks.begin(), joysticks.end(), [instance_id] (decltype(joysticks)::const_reference pair) {
    return SDL_GetJoystickID(pair.first) == instance_id;
  });

  if (it != joysticks.end())
  {
    SDL_CloseJoystick(it->first);

    auto deleted_player_id = it->second;

    joysticks.erase(it);

    if (!parent->m_use_game_controller && g_config->multiplayer_auto_manage_players
        && deleted_player_id != 0 && !parent->m_uses_keyboard[deleted_player_id] &&
        GameSession::current())
    {
      GameSession::current()->on_player_removed(deleted_player_id);
    }
  }
  else
  {
    log_debug << "Joystick was unplugged but was not initially detected: "
              << SDL_GetJoystickName(SDL_GetJoystickFromID(instance_id))
              << std::endl;
  }
}

void
JoystickManager::process_hat_event(const SDL_JoyHatEvent& jhat)
{
  Uint8 changed = hat_state ^ jhat.value;

  if (wait_for_joystick >= 0)
  {
    static const int dirs[] = { SDL_HAT_UP, SDL_HAT_DOWN, SDL_HAT_LEFT, SDL_HAT_RIGHT };
    for (const int dir : dirs)
    {
      if (changed & dir && jhat.value & dir)
      {
        const Control control = Control(wait_for_joystick);
        bind_or_confirm(m_joystick_config.find_hat_conflict(CONFIG_JOY_ID, dir, control),
                        get_joystick_hat_name(dir), control,
                        [this, dir, control] { m_joystick_config.bind_joyhat(CONFIG_JOY_ID, dir, control); });
        break;
      }
    }

    MenuManager::instance().refresh();
    wait_for_joystick = -1;
  }
  else
  {
    if (changed & SDL_HAT_UP)
    {
      auto it = m_joystick_config.m_joy_hat_map.find(std::make_pair(CONFIG_JOY_ID, SDL_HAT_UP));
      if (it != m_joystick_config.m_joy_hat_map.end())
        set_joy_controls(jhat.which, it->second, (jhat.value & SDL_HAT_UP) != 0, InputSourceTracker::SOURCE_HAT);
    }

    if (changed & SDL_HAT_DOWN)
    {
      auto it = m_joystick_config.m_joy_hat_map.find(std::make_pair(CONFIG_JOY_ID, SDL_HAT_DOWN));
      if (it != m_joystick_config.m_joy_hat_map.end())
        set_joy_controls(jhat.which, it->second, (jhat.value & SDL_HAT_DOWN) != 0, InputSourceTracker::SOURCE_HAT);
    }

    if (changed & SDL_HAT_LEFT)
    {
      auto it = m_joystick_config.m_joy_hat_map.find(std::make_pair(CONFIG_JOY_ID, SDL_HAT_LEFT));
      if (it != m_joystick_config.m_joy_hat_map.end())
        set_joy_controls(jhat.which, it->second, (jhat.value & SDL_HAT_LEFT) != 0, InputSourceTracker::SOURCE_HAT);
    }

    if (changed & SDL_HAT_RIGHT)
    {
      auto it = m_joystick_config.m_joy_hat_map.find(std::make_pair(CONFIG_JOY_ID, SDL_HAT_RIGHT));
      if (it != m_joystick_config.m_joy_hat_map.end())
        set_joy_controls(jhat.which, it->second, (jhat.value & SDL_HAT_RIGHT) != 0, InputSourceTracker::SOURCE_HAT);
    }
  }

  hat_state = jhat.value;
}

void
JoystickManager::process_axis_event(const SDL_JoyAxisEvent& jaxis)
{
  if (g_config->ignore_joystick_axis)
    return;

  if (wait_for_joystick >= 0)
  {
    if (abs(jaxis.value) > m_joystick_config.m_dead_zone) {
      const int axis = (jaxis.value < 0) ? -(jaxis.axis + 1) : (jaxis.axis + 1);
      const Control control = Control(wait_for_joystick);
      bind_or_confirm(m_joystick_config.find_axis_conflict(CONFIG_JOY_ID, axis, control),
                      get_joystick_axis_name(axis), control,
                      [this, axis, control] { m_joystick_config.bind_joyaxis(CONFIG_JOY_ID, axis, control); });

      MenuManager::instance().refresh();
      wait_for_joystick = -1;
    }
  }
  else
  {
    // Split the axis into left and right, so that both can be
    // mapped separately (needed for jump/down vs up/down)
    int axis = jaxis.axis + 1;

    auto left = m_joystick_config.m_joy_axis_map.find(std::make_pair(CONFIG_JOY_ID, -axis));
    auto right = m_joystick_config.m_joy_axis_map.find(std::make_pair(CONFIG_JOY_ID, axis));

    if (left == m_joystick_config.m_joy_axis_map.end()) {
      // std::cout << "Unmapped joyaxis " << (int)jaxis.axis << " moved" << std::endl;
    } else {
      if (jaxis.value < -m_joystick_config.m_dead_zone)
        set_joy_controls(jaxis.which, left->second,  true, InputSourceTracker::SOURCE_AXIS);
      else
        set_joy_controls(jaxis.which, left->second, false, InputSourceTracker::SOURCE_AXIS);
    }

    if (right == m_joystick_config.m_joy_axis_map.end()) {
      // std::cout << "Unmapped joyaxis " << (int)jaxis.axis << " moved" << std::endl;
    } else {
      if (jaxis.value > m_joystick_config.m_dead_zone)
        set_joy_controls(jaxis.which, right->second, true, InputSourceTracker::SOURCE_AXIS);
      else
        set_joy_controls(jaxis.which, right->second, false, InputSourceTracker::SOURCE_AXIS);
    }
  }
}

void
JoystickManager::process_button_event(const SDL_JoyButtonEvent& jbutton)
{
  if (wait_for_joystick >= 0)
  {
    if (jbutton.down == true)
    {
      const int button = jbutton.button;
      const Control control = static_cast<Control>(wait_for_joystick);
      bind_or_confirm(m_joystick_config.find_button_conflict(CONFIG_JOY_ID, button, control),
                      get_joystick_button_name(button), control,
                      [this, button, control] { m_joystick_config.bind_joybutton(CONFIG_JOY_ID, button, control); });
      MenuManager::instance().refresh();
      parent->reset();
      wait_for_joystick = -1;
    }
  }
  else
  {
    auto i = m_joystick_config.m_joy_button_map.find(std::make_pair(CONFIG_JOY_ID, static_cast<int>(jbutton.button)));
    if (i == m_joystick_config.m_joy_button_map.end()) {
      log_debug << "Unmapped joybutton " << static_cast<int>(jbutton.button) << " pressed" << std::endl;
    } else {
      set_joy_controls(jbutton.which, i->second, (jbutton.down == true), InputSourceTracker::SOURCE_BUTTON);
    }
  }
}

void
JoystickManager::bind_or_confirm(const std::optional<Control>& conflict, const std::string& input_name,
                                 Control control, const std::function<void ()>& bind)
{
  if (!conflict)
  {
    bind();
    return;
  }

  // Don't silently take the input away from another action.
  auto dialog = std::make_unique<Dialog>();
  dialog->set_text(fmt::format(fmt::runtime(_("\"{}\" is already used for \"{}\".\nReplace it? That action will lose this button.")),
                               input_name, get_control_display_name(*conflict)));
  dialog->clear_buttons();
  dialog->add_default_button(_("Replace"), [bind] {
    bind();
    MenuManager::instance().refresh();
  });
  dialog->add_cancel_button(_("Cancel"));
  MenuManager::instance().set_dialog(std::move(dialog));
}

void
JoystickManager::bind_next_event_to(Control id)
{
  wait_for_joystick = static_cast<int>(id);
}

void
JoystickManager::set_joy_controls(SDL_JoystickID joystick, Control id, bool value, InputSourceTracker::Source source)
{
  auto it = joysticks.find(SDL_GetJoystickFromID(joystick));
  if (it == joysticks.end() || it->second < 0)
    return;

  // Several inputs (axis, hat, buttons) can be mapped to the same control;
  // a control stays held until every source holding it has released it.
  InputSourceTracker& sources = m_sources[it->second];
  Controller& controller = parent->get_controller(it->second);

  const bool held = sources.set(id, source, value);

  if (m_joystick_config.m_jump_with_up_joy &&
      id == Control::UP)
  {
    controller.set_control(Control::JUMP, sources.set(Control::JUMP, InputSourceTracker::SOURCE_MIRROR, held));
  }

  controller.set_control(id, held);
}

void
JoystickManager::on_player_removed(int player_id)
{
  m_sources.erase(player_id);
  auto it2 = std::find_if(joysticks.begin(), joysticks.end(), [player_id](decltype(joysticks)::const_reference pair) {
    return pair.second == player_id;
  });
  if (it2 != joysticks.end())
  {
    it2->second = -1;
    // Try again, in case multiple controllers were bount to a player
    // Recursive call shouldn't go too deep except in hardcore scenarios
    on_player_removed(player_id);
  }
}

bool
JoystickManager::has_corresponding_joystick(int player_id) const
{
  return std::find_if(joysticks.begin(), joysticks.end(), [player_id](decltype(joysticks)::const_reference pair) {
    return pair.second == player_id;
  }) != joysticks.end();
}

int
JoystickManager::rumble(SDL_Joystick* controller) const
{
  if (g_config->multiplayer_buzz_controllers)
  {
    auto controller_properties = SDL_GetJoystickProperties(controller);
    if (controller_properties && SDL_GetBooleanProperty(controller_properties, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false))
    {
      // TODO: Rumble intensity setting (like volume)
      SDL_RumbleJoystick(controller, 0xFFFF, 0xFFFF, 300);
    }
    else
    {
      return 1;
    }
  }

  return 0;
}

void
JoystickManager::bind_joystick(SDL_Joystick* controller, int player_id)
{
  joysticks[controller] = player_id;

  if (!g_config->multiplayer_multibind)
    for (auto& pair2 : joysticks)
      if (pair2.second == player_id && pair2.first != controller)
        pair2.second = -1;
}

void
JoystickManager::rebind_joysticks()
{
  int i = 0;
  for (const auto& joystick : joysticks)
  {
    assert(joystick.first != nullptr);
    if (joystick.second == -1)
      bind_joystick(joystick.first, i++);
  }
}
