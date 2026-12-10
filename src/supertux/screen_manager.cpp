//  SuperTux
//  Copyright (C) 2006 Matthias Braun <matze@braunis.de>
//                2014 Ingo Ruhnke <grumbel@gmail.com>
//                2021 A. Semphris <semphris@protonmail.com>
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

#include "supertux/screen_manager.hpp"

#include "addon/addon_manager.hpp"
#include "audio/sound_manager.hpp"
#include "control/input_manager.hpp"
#include "gui/dialog.hpp"
#include "gui/menu_manager.hpp"
#include "gui/mousecursor.hpp"
#include "object/player.hpp"
#include "sdk/integration.hpp"
#include "squirrel/squirrel_virtual_machine.hpp"
#include "supertux/accessibility.hpp"
#include "supertux/achievements.hpp"
#include "supertux/captions.hpp"
#include "supertux/console.hpp"
#include "supertux/constants.hpp"
#include "supertux/controller_hud.hpp"
#include "supertux/debug.hpp"
#include "supertux/game_manager.hpp"
#include "supertux/game_session.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/level.hpp"
#include "supertux/menu/menu_storage.hpp"
#include "supertux/resources.hpp"
#include "supertux/screen_fade.hpp"
#include "supertux/sector.hpp"
#include "util/log.hpp"
#include "port/emscripten_log.hpp"
#include "video/compositor.hpp"
#include "video/drawing_context.hpp"

#include <stdio.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <cstdlib>
#include <vector>
#include <iostream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

struct ScreenManager::FPS_Stats
{
  FPS_Stats():
    measurements_cnt(0),
    acc_us(0),
    min_us(1000000),
    max_us(0),
    last_fps(0),
    last_fps_min(0),
    last_fps_max(0),
    // Use chrono instead of SDL_GetTicks for more precise FPS measurement
    time_prev(std::chrono::steady_clock::now())
  {
  }

  void report_frame()
  {
    auto time_now = std::chrono::steady_clock::now();
    int dtime_us = static_cast<int>(std::chrono::duration_cast<
      std::chrono::microseconds>(time_now - time_prev).count());
    assert(dtime_us >= 0);  // Steady clock.
    if (dtime_us == 0)
      return;
    time_prev = time_now;

    acc_us += dtime_us;
    ++measurements_cnt;
    if (min_us > dtime_us)
      min_us = dtime_us;
    if (max_us < dtime_us)
      max_us = dtime_us;

    float expired_seconds = static_cast<float>(acc_us) / 1000000.0f;
    if (expired_seconds < 0.5f)
      return;
    // Update values to be printed every 0.5 s
    assert(measurements_cnt > 0);  // ++measurements_cnt above.
    last_fps = static_cast<float>(measurements_cnt) / expired_seconds;
    assert(last_fps > 0);  // measurements_cnt > 0 and expired_seconds >= 0.5f.
    assert(max_us > 0);  // dtime_us > 0.
    last_fps_min = 1000000.0f / static_cast<float>(max_us);
    assert(last_fps_min > 0);  // max_us > 0.
    assert(min_us > 0);  // initialization to 1000000 and dtime_us > 0.
    last_fps_max = 1000000.0f / static_cast<float>(min_us);
    assert(last_fps_max > 0);  // min_us > 0.
    measurements_cnt = 0;
    acc_us = 0;
    min_us = 1000000;
    max_us = 0;
  }

  inline float get_fps() const { return last_fps; }
  inline float get_fps_min() const { return last_fps_min; }
  inline float get_fps_max() const { return last_fps_max; }

  // This returns the highest measured delay between two frames from the
  // previous and current 0.5 s measuring intervals
  float get_highest_max_ms() const
  {
    float previous_max_ms = 1000.0f / last_fps_min;
    if (measurements_cnt > 0) {
      float current_max_ms = static_cast<float>(max_us) / 1000.0f;
      return std::max<float>(previous_max_ms, current_max_ms);
    }
    return previous_max_ms;
  }

private:
  int measurements_cnt;
  int acc_us;
  int min_us;
  int max_us;
  float last_fps;
  float last_fps_min;
  float last_fps_max;
  std::chrono::steady_clock::time_point time_prev;
};

ScreenManager::ScreenManager(VideoSystem& video_system, InputManager& input_manager) :
  m_video_system(video_system),
  m_input_manager(input_manager),
  m_menu_storage(new MenuStorage),
  m_menu_manager(new MenuManager()),
  m_controller_hud(new ControllerHUD),
  m_mobile_controller(),
  last_time(std::chrono::steady_clock::now()),
  elapsed_time(0.0f),
  m_loop_iterations(0),
  m_auto_prediction_check_time(0.0f),
  seconds_per_step(1.0f / LOGICAL_FPS),
  m_fps_statistics(new FPS_Stats()),
  m_speed(1.0),
  m_actions(),
  m_screen_fade(),
  m_screen_stack()
{
}

ScreenManager::~ScreenManager()
{
  achievements::clear_toasts(); // releases the toast's texture before the video system goes
}

void
ScreenManager::push_screen(std::unique_ptr<Screen> screen, std::unique_ptr<ScreenFade> screen_fade)
{
  log_debug << "ScreenManager::push_screen(): " << screen.get() << std::endl;
  assert(screen);
  set_screen_fade(std::move(screen_fade));
  m_actions.emplace_back(Action::PUSH_ACTION, std::move(screen), nullptr);
}

void
ScreenManager::push_screen(std::function<Screen*()> callback, std::unique_ptr<ScreenFade> screen_fade)
{
  log_debug << "ScreenManager::push_screen(): (lambda) " << &callback << std::endl;
  assert(callback);
  set_screen_fade(std::move(screen_fade));
  m_actions.emplace_back(Action::PUSH_ACTION, nullptr, std::move(callback));
}

void
ScreenManager::pop_screen(std::unique_ptr<ScreenFade> screen_fade)
{
  log_debug << "ScreenManager::pop_screen(): stack_size: " << m_screen_stack.size() << std::endl;
  set_screen_fade(std::move(screen_fade));
  m_actions.emplace_back(Action::POP_ACTION);
}

void
ScreenManager::set_screen_fade(std::unique_ptr<ScreenFade> screen_fade)
{
  if (g_config->transitions_enabled)
  {
    m_screen_fade = std::move(screen_fade);
  }
}

void
ScreenManager::quit(std::unique_ptr<ScreenFade> screen_fade)
{
  Integration::close_all();

  // XXX: This was an old thing to attempt to 'save' the game on exit, but
  // because this game is very weird it will save the worldmap when you exit
  // even when you're on the titlescreen, but this can now break your save
  // because of the save-version check. A proper solution could be employed, but
  // 0.7 releases today so I'm just gonna turn it off. It's rather harmless,
  // anyway.

  //  GameManager::current()->save();

#ifdef __EMSCRIPTEN__
  g_config->save();
#endif

  set_screen_fade(std::move(screen_fade));
  m_actions.emplace_back(Action::QUIT_ACTION);
}

void
ScreenManager::on_window_resize()
{
  m_menu_manager->on_window_resize();

  for (const auto& screen : m_screen_stack)
    screen->on_window_resize();
}

void
ScreenManager::draw_fps(DrawingContext& context, FPS_Stats& fps_statistics)
{
  // The fonts are not monospace, so the numbers need to be drawn separately
  Vector pos(context.get_width() - BORDER_X, BORDER_Y + 50);
  context.color().draw_text(Resources::small_font, "FPS  min / avg / max",
    pos, ALIGN_RIGHT, LAYER_HUD);
  static const float w2 = Resources::small_font->get_text_width("999.9 /");
  static const float w3 = Resources::small_font->get_text_width("999.9");
  char str1[60];
  char str2[60];
  char str3[60];
  int str_length = sizeof(str1);
  snprintf(str1, str_length, "%3.1f /",
    static_cast<double>(fps_statistics.get_fps_min()));
  snprintf(str2, str_length, "%3.1f /",
    static_cast<double>(fps_statistics.get_fps()));
  snprintf(str3, str_length, "%3.1f",
    static_cast<double>(fps_statistics.get_fps_max()));
  pos.y += 15;
  context.color().draw_text(Resources::small_font, str3,
    pos, ALIGN_RIGHT, LAYER_HUD);
  pos.x -= w3;
  context.color().draw_text(Resources::small_font, str2,
    pos, ALIGN_RIGHT, LAYER_HUD);
  pos.x -= w2;
  context.color().draw_text(Resources::small_font, str1,
    pos, ALIGN_RIGHT, LAYER_HUD);
}

void
ScreenManager::draw_player_pos(DrawingContext& context)
{
  if (auto session = GameSession::current())
  {
    Sector& sector = session->get_current_sector();

    float height = 0;
    for (const auto* p : sector.get_players())
    {
      auto pos = p->get_pos();
      auto pos_text = "X:" + std::to_string(int(pos.x)) + " Y:" + std::to_string(int(pos.y));

      context.color().draw_text(
        Resources::small_font, pos_text,
        Vector(context.get_width() - Resources::small_font->get_text_width("99999x99999") - BORDER_X,
              BORDER_Y + 60 + height), ALIGN_LEFT, LAYER_HUD);

      height += 30;
    }
  }
}

void
ScreenManager::draw(Compositor& compositor, FPS_Stats& fps_statistics)
{
  assert(!m_screen_stack.empty());

  // draw the actual screen
  m_screen_stack.back()->draw(compositor);

  // draw effects and hud
  auto& context = compositor.make_context(true);
  m_menu_manager->draw(context);

  if (m_screen_fade) {
    m_screen_fade->draw(context);
  }

  Console::current()->draw(context);

  Captions::draw(context, g_real_time);

  achievements::draw_toast(context, g_real_time);

  if (g_config->mobile_controls)
    m_mobile_controller.draw(context);

  if (g_config->show_fps)
    draw_fps(context, fps_statistics);

  if (g_config->show_controller) {
    m_controller_hud->draw(context);
  }

  if (g_config->show_player_pos) {
    draw_player_pos(context);
  }

  MouseCursor::current()->draw(context);

  // render everything
  compositor.render();
}

void
ScreenManager::update_gamelogic(float dt_sec)
{
  Controller& controller = m_input_manager.get_controller();

  if (g_config->mobile_controls)
  {
    m_mobile_controller.update();
    m_mobile_controller.apply(controller);
  }

  SquirrelVirtualMachine::current()->update(g_game_time);

  if (!m_screen_stack.empty())
  {
    m_screen_stack.back()->update(dt_sec, controller);
  }

  m_menu_manager->process_input(controller);

  if (m_screen_fade)
  {
    m_screen_fade->update(dt_sec);
  }

  Console::current()->update(dt_sec);
}

void
ScreenManager::process_events()
{
  m_input_manager.update();
  SDL_Event event;
  auto session = GameSession::current();
  while (SDL_PollEvent(&event))
  {
    auto window_size = m_video_system.get_window_size();
    auto window_width = window_size.width * 1.0f;
    auto window_height = window_size.height * 1.0f;

    switch (event.type)
    {
      case SDL_EVENT_FINGER_DOWN:
      {
        SDL_Event old_event = event;

        SDL_Event event2;

        if (m_mobile_controller.process_finger_down_event(event.tfinger))
          break; // Event was processed by touch controls, do not generate mouse event

        event2.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event2.button.button = SDL_BUTTON_LEFT;
        event2.button.x = Sint32(old_event.tfinger.x * window_width);
        event2.button.y = Sint32(old_event.tfinger.y * window_height);
        SDL_PushEvent(&event2);

        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.x = event2.button.x;
        event.motion.y = event2.button.y;
        MouseCursor::current()->set_pos(event.button.x, event.button.y);
        break;
      }

      case SDL_EVENT_FINGER_UP:
      {
        SDL_Event old_event = event;

        // Always generate mouse up event, because the finger can generate mouse click
        // and then move to the screen button, and the mouse button will stay pressed
        SDL_Event event2;
        event2.type = SDL_EVENT_MOUSE_BUTTON_UP;
        event2.button.button = SDL_BUTTON_LEFT;
        event2.button.x = Sint32(old_event.tfinger.x * window_width);
        event2.button.y = Sint32(old_event.tfinger.y * window_height);
        SDL_PushEvent(&event2);

        if (m_mobile_controller.process_finger_up_event(event.tfinger))
          break; // Event was processed by touch controls, do not generate mouse event

        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.x = event2.button.x;
        event.motion.y = event2.button.y;
        MouseCursor::current()->set_pos(event.button.x, event.button.y);
        break;
      }

      case SDL_EVENT_FINGER_CANCELED:
      {
        // Release held virtual buttons, and any mouse click generated by this finger
        m_mobile_controller.process_finger_cancel_event(event.tfinger);

        SDL_Event event2{};
        event2.type = SDL_EVENT_MOUSE_BUTTON_UP;
        event2.button.button = SDL_BUTTON_LEFT;
        event2.button.x = Sint32(event.tfinger.x * window_width);
        event2.button.y = Sint32(event.tfinger.y * window_height);
        SDL_PushEvent(&event2);
        break;
      }

      case SDL_EVENT_FINGER_MOTION:
        SDL_Event old_event = event;

        if (m_mobile_controller.process_finger_motion_event(event.tfinger))
          break; // Event was processed by touch controls, do not generate mouse event

        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.x = Sint32(old_event.tfinger.x * window_width);
        event.motion.y = Sint32(old_event.tfinger.y * window_height);
        event.motion.xrel = Sint32(old_event.tfinger.dx * window_width);
        event.motion.yrel = Sint32(old_event.tfinger.dy * window_height);
        MouseCursor::current()->set_pos(event.motion.x, event.motion.y);
        break;
    }
    m_input_manager.process_event(event);

#define LOGMOUSEY(var) VideoSystem::current()->get_viewport().to_logical(0, var).y
    // If the console is focused, try to funnel mouse events into that. Lisp
    // programmers would be proud!
    // TODO: Dragging-like logic is a little funky, but it's not a big deal
    if (Console::current()->hasFocus() &&
        ((event.type == SDL_EVENT_MOUSE_WHEEL && LOGMOUSEY(event.wheel.mouse_y) < Console::HEIGHT) ||
         ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
           event.type == SDL_EVENT_MOUSE_BUTTON_UP) && LOGMOUSEY(event.button.y) < Console::HEIGHT) ||
         (event.type == SDL_EVENT_MOUSE_MOTION && LOGMOUSEY(event.motion.y) < Console::HEIGHT)))
    {
      if (event.type == SDL_EVENT_MOUSE_WHEEL)
        Console::current()->scroll(-event.wheel.y * 2);
    }
    else
    {
      m_menu_manager->event(event);
      m_screen_stack.back()->event(event);
    }
#undef LOGMOUSEY

    switch (event.type)
    {
      case SDL_EVENT_QUIT:
        quit();
        break;

      case SDL_EVENT_WINDOW_RESIZED:
        m_video_system.on_resize(event.window.data1, event.window.data2);
        on_window_resize();
        break;

      case SDL_EVENT_WINDOW_HIDDEN:
      case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (g_config->pause_on_focusloss)
        {
          if (session != nullptr && session->is_active() && !Level::current()->m_suppress_pause_menu)
          {
            session->toggle_pause();
          }
        }
        break;
      case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
        if (!g_config->use_fullscreen)
        {
          g_config->use_fullscreen = true;
          m_video_system.apply_config();
          m_menu_manager->on_window_resize();
        }
        break;
      
      case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        if (g_config->use_fullscreen)
        {
          g_config->use_fullscreen = false;
          m_video_system.apply_config();
          m_menu_manager->on_window_resize();
        }
        break;

      case SDL_EVENT_KEY_DOWN:
        if (event.key.key == SDLK_F10)
        {
          g_config->show_fps = !g_config->show_fps;
        }
#ifndef __EMSCRIPTEN__ // Emscripten builds manage this through JS code
        else if (event.key.key == SDLK_F11 ||
                 ((event.key.mod & SDL_KMOD_LALT || event.key.mod & SDL_KMOD_RALT) &&
                 (event.key.key == SDLK_KP_ENTER || event.key.key == SDLK_RETURN)))
        {
          g_config->use_fullscreen = !g_config->use_fullscreen;
          m_video_system.apply_config();
          m_menu_manager->on_window_resize();
        }
#endif
#ifdef STEAM_BUILD
        // Shift+Tab opens the overlay; pause the game
        else if (event.key.key == SDLK_TAB &&
                 (event.key.mod & SDL_KMOD_LSHIFT || event.key.mod & SDL_KMOD_RSHIFT))
        {
          if (session != nullptr && session->is_active() && !Level::current()->m_suppress_pause_menu)
          {
            session->toggle_pause();
          }
        }
#endif
        else if (event.key.key == SDLK_PRINTSCREEN ||
                 event.key.key == SDLK_F12)
        {
          m_video_system.request_screenshot();
        }
        else if (event.key.key == SDLK_F2 &&
                 event.key.mod & SDL_KMOD_CTRL)
        {
          if ((g_config->developer_mode = !g_config->developer_mode) == true)
          {
            SoundManager::current()->play("sounds/excellent.wav");
          }
          log_info << "developer mode: " << g_config->developer_mode << std::endl;
        }
        break;

      // NOTE: Steam recommends leaving this behavior in. If it turns out to be
      // impractical for users, please add `#ifdef STEAM_BUILD` code around it.
      case SDL_EVENT_JOYSTICK_REMOVED:
      case SDL_EVENT_GAMEPAD_REMOVED:
        if (session != nullptr && session->is_active() && !Level::current()->m_suppress_pause_menu)
        {
          session->toggle_pause();
        }
        break;
    }
  }
}

bool
ScreenManager::has_pending_fadeout() const
{
  return m_screen_fade && !m_screen_fade->done();
}

void
ScreenManager::handle_screen_switch()
{
  if (has_pending_fadeout())
  {
    // wait till the fadeout is completed before switching screens
  }
  else
  {
    m_screen_fade.reset();

    // Screen::setup() might push more screens, so loop till everything is done
    while (!m_actions.empty())
    {
      // keep track of the current screen, as only that needs a call to Screen::leave()
      auto current_screen = m_screen_stack.empty() ? nullptr : m_screen_stack.back().get();

      // move actions to a new vector since setup() might modify it
      auto actions = std::move(m_actions);
      bool quit_action_triggered = false;

      for (auto& action : actions)
      {
        switch (action.type)
        {
          case Action::POP_ACTION:
            assert(!m_screen_stack.empty());
            if (current_screen == m_screen_stack.back().get())
            {
              m_screen_stack.back()->leave();
              current_screen = nullptr;
            }
            m_screen_stack.pop_back();
            break;

          case Action::PUSH_ACTION:
            if (!action.screen && action.callback)
            {
              m_screen_stack.push_back(std::unique_ptr<Screen>(action.callback()));
            }
            else
            {
              m_screen_stack.push_back(std::move(action.screen));
            }
            break;

          case Action::QUIT_ACTION:
            m_screen_stack.clear();
            current_screen = nullptr;
            quit_action_triggered = true;
            break;
        }
      }

      if (!quit_action_triggered)
      {
        if (m_screen_stack.empty())
        {
          log_debug << "ScreenManager::handle_screen_switch(): screen stack is empty, quitting." << std::endl;
          break;
        }

        if (current_screen != m_screen_stack.back().get())
        {
          g_debug.set_game_speed_multiplier(1.f);

          if (current_screen != nullptr)
          {
            current_screen->leave();
          }

          if (!m_screen_stack.empty())
          {
            m_screen_stack.back()->setup();
            m_speed = 1.0;
            SquirrelVirtualMachine::current()->wakeup_screenswitch();
          }
        }
      }
    }
  }
}

void
ScreenManager::autotest_note_frame_drawn()
{
  // Headless CI smoke test: SUPERTUX_AUTOTEST_FRAMES=N takes a screenshot
  // after N drawn frames, then quits cleanly (exit 0, config saved).
  // Unset or 0: no overhead, no behavior change.
  static const int wanted = []{
    const char* v = std::getenv("SUPERTUX_AUTOTEST_FRAMES");
    return v ? std::max(0, std::atoi(v)) : 0;
  }();
  if (wanted <= 0)
    return;
  static int drawn = 0;
  ++drawn;

  // SUPERTUX_AUTOTEST_KEYS="Down,Return,Escape,..." presses one key (SDL key
  // name) every 15 drawn frames from frame 15 on, so a smoke run can open a
  // menu before the screenshot. A token "+Key" presses and holds the key, "-Key"
  // releases it. Unset: nothing happens.
  static const std::vector<std::string> keys = []{
    std::vector<std::string> result;
    if (const char* v = std::getenv("SUPERTUX_AUTOTEST_KEYS"))
    {
      std::string name;
      for (const char* c = v;; ++c)
      {
        if (*c == ',' || *c == '\0')
        {
          if (!name.empty())
            result.push_back(name);
          name.clear();
          if (*c == '\0')
            break;
        }
        else
          name += *c;
      }
    }
    return result;
  }();
  // A name with a leading '+' only presses the key and keeps it held ("+Down" ducks), and
  // "-Down" lets it go again: that is how a run can hold a direction or the jump key.
  const auto key_event = [&](size_t index, bool first_half) {
    std::string name = keys[index];
    const bool hold = !name.empty() && name[0] == '+';
    const bool release = !name.empty() && name[0] == '-';
    const bool plain = !hold && !release;
    if (!plain)
      name.erase(0, 1);
    // A plain name is pressed now and released a few frames later; "+" and "-" act once, now.
    if (!first_half && !plain)
      return;
    const SDL_Keycode key = SDL_GetKeyFromName(name.c_str());
    if (key == SDLK_UNKNOWN)
      return;
    const bool down = first_half && !release;
    SDL_Event ev{};
    ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    ev.key.key = key;
    ev.key.scancode = SDL_GetScancodeFromKey(key, nullptr);
    ev.key.down = down;
    SDL_PushEvent(&ev);
  };
  if (!keys.empty() && drawn % 15 == 0 && static_cast<size_t>(drawn / 15) <= keys.size())
  {
    key_event(static_cast<size_t>(drawn / 15 - 1), true);
  }
  else if (!keys.empty() && drawn % 15 == 3 && drawn / 15 >= 1 && static_cast<size_t>(drawn / 15) <= keys.size())
  {
    // Release a few frames later: a press and release in one frame is not seen as a press.
    key_event(static_cast<size_t>(drawn / 15 - 1), false);
  }

  if (drawn < wanted)
    return;
  log_info << "[autotest] " << drawn << " frames drawn; screenshot + quit" << std::endl;
  m_video_system.do_take_screenshot();
  quit();
}

void
ScreenManager::frame_stats_note_frame_drawn()
{
  // SUPERTUX_FRAME_STATS=N logs the interval distribution between drawn frames
  // (and loop iterations per frame) every N drawn frames. Unset: no overhead.
  static const int window = []{
    const char* v = std::getenv("SUPERTUX_FRAME_STATS");
    return v ? std::max(0, std::atoi(v)) : 0;
  }();
  if (window <= 0)
    return;
  static std::vector<double> intervals_ms;
  static std::chrono::steady_clock::time_point prev;
  static bool have_prev = false;
  static std::clock_t cpu_prev = 0;
  static unsigned long long iter_prev = 0;
  const auto now = std::chrono::steady_clock::now();
  if (have_prev)
    intervals_ms.push_back(std::chrono::duration<double, std::milli>(now - prev).count());
  if (!have_prev) { cpu_prev = std::clock(); iter_prev = m_loop_iterations; }
  prev = now;
  have_prev = true;
  if (static_cast<int>(intervals_ms.size()) < window)
    return;
  std::sort(intervals_ms.begin(), intervals_ms.end());
  double sum = 0.0;
  for (double v : intervals_ms) sum += v;
  const double n = static_cast<double>(intervals_ms.size());
  const double mean = sum / n;
  double var = 0.0;
  for (double v : intervals_ms) var += (v - mean) * (v - mean);
  auto pct = [&](double p) { return intervals_ms[static_cast<size_t>(p * (n - 1))]; };
  log_info << "FRAMESTATS n=" << intervals_ms.size()
           << " mean_ms=" << mean << " stddev_ms=" << std::sqrt(var / n)
           << " min_ms=" << intervals_ms.front() << " p50_ms=" << pct(0.5)
           << " p99_ms=" << pct(0.99) << " max_ms=" << intervals_ms.back()
           << " prediction=" << (g_config->use_frame_prediction() ? 1 : 0) << std::endl;
  const double cpu_ms = 1000.0 * static_cast<double>(std::clock() - cpu_prev) / CLOCKS_PER_SEC;
  log_info << "FRAMESTATS cpu_ms_per_frame=" << cpu_ms / n
           << " loop_iters_per_frame=" << static_cast<double>(m_loop_iterations - iter_prev) / n << std::endl;
  intervals_ms.clear();
  have_prev = false;
}

void
ScreenManager::update_auto_frame_prediction()
{
  // On displays running well above the logic rate (e.g. 120-165 Hz vs. 66.7 Hz)
  // drawing only after a logic step repeats frames unevenly (judder). Frame
  // prediction draws every vsync with interpolated/extrapolated positions, so
  // switch it on automatically there. Needs vsync, otherwise the loop would not
  // be paced and spin. Not used on Emscripten: requestAnimationFrame paces the
  // loop and SDL cannot report the browser's refresh rate.
  bool active = false;
#ifndef __EMSCRIPTEN__
  if (g_config->frame_prediction_auto && !g_config->frame_prediction &&
      m_video_system.get_vsync() != 0)
  {
    float refresh = 0.0f;
    if (const char* v = std::getenv("SUPERTUX_REFRESH_HZ")) // test override
    {
      refresh = static_cast<float>(std::atof(v));
    }
    else if (SDL_Window* window = m_video_system.get_window())
    {
      if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)))
        refresh = mode->refresh_rate;
    }
    active = refresh >= 1.4f * LOGICAL_FPS;
  }
#endif
  if (active != g_config->frame_prediction_auto_active)
  {
    log_info << "Automatic frame prediction " << (active ? "enabled" : "disabled") << std::endl;
    g_config->frame_prediction_auto_active = active;
  }
}

void ScreenManager::loop_iter()
{
  ++m_loop_iterations;
  auto now = std::chrono::steady_clock::now();
  auto nsecs = std::chrono::duration_cast<std::chrono::nanoseconds>(now - last_time).count();
  elapsed_time += 1e-9f * static_cast<float>(nsecs);
  g_real_time += 1e-9f * static_cast<float>(nsecs);
  last_time = now;

  float max_elapsed_time = 4 * seconds_per_step;
  if (elapsed_time > max_elapsed_time) {
    // when the game loads up or levels are switched the elapsed_ticks grows
    // extremely large, so we just reduce those large time jumps to what can
    // be processed within a single frame.
    elapsed_time = max_elapsed_time;
  }

  // The display (or its refresh rate) can change at runtime; re-check once a second.
  m_auto_prediction_check_time -= static_cast<float>(nsecs) * 1e-9f;
  if (m_auto_prediction_check_time <= 0.0f)
  {
    m_auto_prediction_check_time = 1.0f;
    update_auto_frame_prediction();
  }

  bool always_draw = g_debug.draw_redundant_frames || g_config->use_frame_prediction();

  if (elapsed_time < seconds_per_step && !always_draw) {
#ifndef __EMSCRIPTEN__
    // Native builds need to sleep to avoid busy-waiting. The Emscripten main
    // loop is already paced by requestAnimationFrame; SDL_Delay would suspend
    // and asynchronously rewind a browser frame callback through Asyncify.
    // Sleep until the next logic step is due. Rounding up (never truncating to
    // ms) avoids waking early and spinning through SDL_Delay(0); DelayPrecise
    // corrects for coarse OS timer granularity (e.g. Windows).
    // With vsync the present call already blocked, so elapsed_time includes
    // that wait and the remaining sleep here is only what is actually left.
    const double remaining_ns = std::ceil(1e9 * static_cast<double>(seconds_per_step - elapsed_time));
    if (remaining_ns > 0.0)
      SDL_DelayPrecise(static_cast<Uint64>(remaining_ns));
#endif
    return;
  }

  // Useful if screens edit their status without switching screens
  Integration::update_status_all(m_screen_stack.back()->get_status());
  Integration::update_all();

  float speed_multiplier = g_debug.get_game_speed_multiplier();
  // Assist mode: slow gameplay (levels only; menus, fades and the editor keep real time).
  // Savegames and level statistics are in game time, so they are unaffected.
  if (!m_screen_stack.empty() && dynamic_cast<GameSession*>(m_screen_stack.back().get()))
    speed_multiplier *= accessibility::game_speed_factor(g_config->assist_game_speed);
  int steps = static_cast<int>(std::floor(elapsed_time / seconds_per_step));

  // Do not calculate more than a few steps at once
  // The maximum number of steps executed before drawing a frame is
  // adjusted to the current average frame rate
  float fps = m_fps_statistics->get_fps();
  if (fps != 0) {
    // Skip if fps not ready yet (during first 0.5 seconds of startup).
    float seconds_per_frame = 1.0f / fps;
    int max_steps_per_frame = static_cast<int>(
      ceilf(seconds_per_frame / seconds_per_step));
    if (max_steps_per_frame < 2)
      // max_steps_per_frame is very negative when the fps value is zero
      // Furthermore, the game should always be able to execute
      // up to two steps before drawing a frame
      max_steps_per_frame = 2;
    if (max_steps_per_frame > 4)
      // When the game is very laggy, it should slow down instead of
      // calculating lots of steps at once so that the player can still
      // control Tux reasonably;
      // four steps per frame approximately corresponds to a 16 FPS gameplay
      max_steps_per_frame = 4;
    steps = std::min<int>(steps, max_steps_per_frame);
  }

  for (int i = 0; i < steps; ++i) {
    // Perform a logical game step; seconds_per_step is set to a fixed value
    // so that the game is deterministic.
    // In cases which don't affect regular gameplay, such as the
    // end sequence and debugging, dtime can be changed.
    float dtime = seconds_per_step * m_speed * speed_multiplier;
    g_game_time += dtime;
    process_events();
    update_gamelogic(dtime);
    elapsed_time -= seconds_per_step;
  }

  // When the game is laggy, real time may be >1 step after the game time
  // To avoid predicting positions too far ahead, when using frame prediction,
  // limit the draw time offset to at most one step.
  float time_offset = m_speed * speed_multiplier * std::min(elapsed_time, seconds_per_step);

  if (((steps > 0 && !m_screen_stack.empty())
      || always_draw) && m_actions.empty() || m_screen_fade) {
    // Draw a frame
    static bool first_frame_reported = false;
    if (!first_frame_reported)
      supertux_wasm_phase("first frame: drawing");
    Compositor compositor(m_video_system, g_config->use_frame_prediction() ? time_offset : 0.0f);
    draw(compositor, *m_fps_statistics);
    if (!first_frame_reported)
    {
      first_frame_reported = true;
      supertux_wasm_phase("FIRST_FRAME_RENDERED");
    }
    m_fps_statistics->report_frame();
    frame_stats_note_frame_drawn();
    autotest_note_frame_drawn();
  }

  SoundManager::current()->update();

  handle_screen_switch();

#ifdef __EMSCRIPTEN__
  EM_ASM({
    supertux2_syncfs();
  }, 0); // EM_ASM is a variadic macro and Clang requires at least 1 value for the variadic argument
#endif
}

#ifdef __EMSCRIPTEN__
static void g_loop_iter() {
  auto screen_manager = ScreenManager::current();
  screen_manager->loop_iter();
}
#endif

void
ScreenManager::run()
{
  supertux_wasm_phase("ScreenManager::run: initializing integrations");
  Integration::init_all();
  supertux_wasm_phase("ScreenManager::run: integrations initialized");

  handle_screen_switch();
#ifdef __EMSCRIPTEN__
  supertux_wasm_phase("ScreenManager::run: registering browser main loop");
  emscripten_set_main_loop(g_loop_iter, -1, 1);
#else
  while (!m_screen_stack.empty()) {
    loop_iter();
  }
#endif
}
