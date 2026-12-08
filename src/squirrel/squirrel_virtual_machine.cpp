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

#include "squirrel/squirrel_virtual_machine.hpp"

#include <cstring>
#include <iostream>
#include <sstream>
#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>

#include "physfs/ifile_stream.hpp"
#include "squirrel/script_error_filter.hpp"
#include "squirrel/squirrel_scheduler.hpp"
#include "squirrel/squirrel_thread_queue.hpp"
#include "squirrel/squirrel_util.hpp"
#include "squirrel/supertux_api.hpp"
#include "supertux/console.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "util/log.hpp"

#ifdef __clang__
__attribute__((__format__ (__printf__, 2, 0)))
#endif
static void printFunc(HSQUIRRELVM, const char* fmt, ...)
{
  char buf[4096];
  const char separator[] = "\n";
  va_list arglist;
  va_start(arglist, fmt);
  vsnprintf(buf, sizeof(buf), fmt, arglist);
  const char* ptr = strtok(buf, separator);
  while (ptr != nullptr)
  {
    ConsoleBuffer::output << "[SCRIPTING] " << ptr << std::endl;
    ptr = strtok(nullptr, separator);
  }
  va_end(arglist);
}

namespace {

ScriptErrorFilter s_error_filter;

/** Shows a script error in the in-game console (and stderr) with a visible
    prefix. Identical messages are rate-limited to avoid flooding. */
void report_script_error(const std::string& message)
{
  int suppressed = 0;
  if (!s_error_filter.should_emit(message, static_cast<double>(SDL_GetTicks()) / 1000.0, suppressed))
    return;

  std::string line = "[SCRIPT ERROR] " + message;
  if (suppressed > 0)
    line += " (repeated " + std::to_string(suppressed) + " more times)";

  if (g_config && g_config->developer_mode &&
      Console::current() && !Console::current()->hasFocus())
  {
    Console::current()->open();
  }

  if (ConsoleBuffer::current())
    ConsoleBuffer::current()->addLines(line);
  else
    std::cerr << line << std::endl;
}

void compile_error_func(HSQUIRRELVM, const SQChar* desc, const SQChar* source, SQInteger line, SQInteger column)
{
  std::ostringstream out;
  out << (source ? source : "?") << ":" << line << ":" << column << ": " << (desc ? desc : "unknown error");
  report_script_error(out.str());
}

SQInteger runtime_error_func(HSQUIRRELVM vm)
{
  const SQChar* error = nullptr;
  std::ostringstream out;
  if (sq_gettop(vm) >= 2 && SQ_SUCCEEDED(sq_getstring(vm, 2, &error)))
    out << error;
  else
    out << "unknown error";

  SQStackInfos si;
  if (SQ_SUCCEEDED(sq_stackinfos(vm, 1, &si)))
  {
    out << " (in " << (si.funcname ? si.funcname : "unknown")
        << "() at " << (si.source ? si.source : "?") << ":" << si.line << ")";
  }
  report_script_error(out.str());
  return 0;
}

} // namespace

static const char* DEFAULT_SCRIPT_FILE = "scripts/default.nut";

SquirrelVirtualMachine::SquirrelVirtualMachine() :
  m_vm(64, ssq::Libs::BLOB | ssq::Libs::MATH | ssq::Libs::STRING),
  m_screenswitch_queue(),
  m_scheduler()
{
  m_vm.setForeignPtr(this);

  m_screenswitch_queue = std::make_unique<SquirrelThreadQueue>(m_vm);
  m_scheduler = std::make_unique<SquirrelScheduler>(m_vm);

  // Set print function.
  m_vm.setPrintFunc(&printFunc, &printFunc);

  // Report compile and runtime errors as single, prefixed console lines
  // instead of the multi-line callstack dump of the standard handlers.
  m_vm.setCompileErrorFunc(&compile_error_func);
  m_vm.setRuntimeErrorFunc(&runtime_error_func);

  // Remove rand and srand calls from sqstdmath, we'll provide our own.
  m_vm.remove("srand");
  m_vm.remove("rand");

  // Register SuperTux API.
  register_supertux_scripting_api(m_vm);

  // Try to load the default script.
  try
  {
    IFileStream stream(DEFAULT_SCRIPT_FILE);
    m_vm.run(m_vm.compileSource(stream, DEFAULT_SCRIPT_FILE));
  }
  catch (const std::exception& err)
  {
    log_warning << "Couldn't load 'default.nut': " << err.what() << std::endl;
  }
}

SquirrelVirtualMachine::~SquirrelVirtualMachine()
{
}

void
SquirrelVirtualMachine::update(float dt_sec)
{
  m_scheduler->update(g_game_time);
}

SQInteger
SquirrelVirtualMachine::wait_for_seconds(HSQUIRRELVM vm, float seconds)
{
  return m_scheduler->schedule_thread(vm, g_game_time + seconds, false);
}

SQInteger
SquirrelVirtualMachine::skippable_wait_for_seconds(HSQUIRRELVM vm, float seconds)
{
  return m_scheduler->schedule_thread(vm, g_game_time + seconds, true);
}

SQInteger
SquirrelVirtualMachine::wait_for_screenswitch(HSQUIRRELVM vm)
{
  return m_screenswitch_queue->add(vm);
}

void
SquirrelVirtualMachine::wakeup_screenswitch()
{
  m_screenswitch_queue->wakeup();
}
