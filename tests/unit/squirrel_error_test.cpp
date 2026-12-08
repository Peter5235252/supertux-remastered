//  SuperTux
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
#include <gtest/gtest.h>

#include <algorithm>

#include <physfs.h>

#include "squirrel/squirrel_virtual_machine.hpp"
#include "supertux/console.hpp"

namespace {

bool has_line(const ConsoleBuffer& buffer, const std::string& needle)
{
  return std::any_of(buffer.m_lines.begin(), buffer.m_lines.end(),
                     [&needle](const std::string& line) {
                       return line.find("[SCRIPT ERROR]") != std::string::npos &&
                              line.find(needle) != std::string::npos;
                     });
}

} // namespace

TEST(SquirrelErrorTest, errors_reach_the_console_with_prefix_and_are_rate_limited)
{
  ASSERT_NE(PHYSFS_init("squirrel_error_test"), 0);
  ASSERT_NE(PHYSFS_mount(SUPERTUX_GAME_DATA_DIR, nullptr, 1), 0);

  {
    ConsoleBuffer buffer;
    SquirrelVirtualMachine svm;
    ssq::VM& vm = svm.get_vm();

    // Compile error.
    try { vm.run(vm.compileSource("this is not squirrel (")); }
    catch (const std::exception&) {}
    EXPECT_TRUE(has_line(buffer, "buffer:1"));

    // Runtime error, repeated many times.
    const size_t before = buffer.m_lines.size();
    for (int i = 0; i < 50; ++i)
    {
      try { vm.run(vm.compileSource("local x = missing_function_xyz();")); }
      catch (const std::exception&) {}
    }
    EXPECT_TRUE(has_line(buffer, "missing_function_xyz"));
    // The wrapped lines of one report only, not 50.
    EXPECT_LT(buffer.m_lines.size() - before, 5u);
  }

  PHYSFS_deinit();
}
