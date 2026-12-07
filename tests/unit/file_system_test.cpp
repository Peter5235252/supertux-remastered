//  SuperTux
//  Copyright (C) 2018 Ingo Ruhnke <grumbel@gmail.com>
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

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <physfs.h>

#include "util/file_system.hpp"

namespace fs = std::filesystem;

TEST(FileSystem, join)
{
  EXPECT_EQ("foo/bar/", FileSystem::join("foo/bar", ""));
  EXPECT_EQ("foo/bar", FileSystem::join("", "foo/bar"));
  EXPECT_EQ("foo/bar/baz/boing", FileSystem::join("foo/bar", "baz/boing"));
  EXPECT_EQ("foo/bar/baz/boing", FileSystem::join("foo/bar", "/baz/boing"));
  EXPECT_EQ("foo/bar/baz/boing", FileSystem::join("foo/bar/", "/baz/boing"));
  EXPECT_EQ("/foo/bar/baz/boing", FileSystem::join("/foo/bar", "baz/boing"));
}

TEST(FileSystem, relpath)
{
  EXPECT_EQ("levels/juser/level.stl", FileSystem::relpath("/levels/juser/level.stl", "/"));
  EXPECT_EQ("juser/level.stl", FileSystem::relpath("/levels/juser/level.stl", "/levels"));
  EXPECT_EQ("level.stl", FileSystem::relpath("/levels/juser/level.stl", "/levels/juser"));
}

TEST(FileSystem, name_helpers)
{
  EXPECT_EQ("/a/b/", FileSystem::dirname("/a/b/c.stl"));
  EXPECT_EQ("c.stl", FileSystem::basename("/a/b/c.stl"));
  EXPECT_EQ(".stl", FileSystem::extension("/a/b/c.stl"));
  EXPECT_EQ("/a/b/c", FileSystem::strip_extension("/a/b/c.stl"));
  EXPECT_EQ("/blup/bar", FileSystem::normalize("blup/bla/blo/../../bar"));
}

/** Fixture that points PhysFS at a fresh temporary directory, used both as
    write directory and as the search path root. */
class FileSystemPhysFS : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_dir = fs::temp_directory_path() /
      ("supertux_fs_test_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) +
       "_" + ::testing::UnitTest::GetInstance()->current_test_info()->name());
    fs::remove_all(m_dir);
    fs::create_directories(m_dir);

    ASSERT_NE(PHYSFS_init("file_system_test"), 0);
    m_initialized = true;
    ASSERT_NE(PHYSFS_setWriteDir(m_dir.string().c_str()), 0) << PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode());
    ASSERT_NE(PHYSFS_mount(m_dir.string().c_str(), nullptr, 1), 0) << PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode());
  }

  void TearDown() override
  {
    if (m_initialized)
      PHYSFS_deinit();
    std::error_code ec;
    fs::remove_all(m_dir, ec);
  }

  void write(const std::string& name, const std::string& content)
  {
    std::ofstream out(m_dir / name, std::ios::binary);
    out << content;
  }

  std::string read(const std::string& name) const
  {
    std::ifstream in(m_dir / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }

  bool exists(const std::string& name) const { return fs::exists(m_dir / name); }

  fs::path m_dir;
  bool m_initialized = false;
};

TEST_F(FileSystemPhysFS, rename_moves_file)
{
  write("old.txt", "hello world");
  EXPECT_TRUE(FileSystem::rename("old.txt", "new.txt"));
  EXPECT_FALSE(exists("old.txt"));
  ASSERT_TRUE(exists("new.txt"));
  EXPECT_EQ("hello world", read("new.txt"));
}

TEST_F(FileSystemPhysFS, rename_binary_and_empty_files)
{
  const std::string binary("a\0b\0\xff", 5);
  write("bin.dat", binary);
  EXPECT_TRUE(FileSystem::rename("bin.dat", "bin2.dat"));
  EXPECT_EQ(binary, read("bin2.dat"));

  write("empty.txt", "");
  EXPECT_TRUE(FileSystem::rename("empty.txt", "empty2.txt"));
  EXPECT_FALSE(exists("empty.txt"));
  ASSERT_TRUE(exists("empty2.txt"));
  EXPECT_EQ("", read("empty2.txt"));
}

TEST_F(FileSystemPhysFS, rename_same_name_is_noop)
{
  write("keep.txt", "precious data");
  EXPECT_TRUE(FileSystem::rename("keep.txt", "keep.txt"));
  ASSERT_TRUE(exists("keep.txt"));
  EXPECT_EQ("precious data", read("keep.txt"));
}

TEST_F(FileSystemPhysFS, rename_missing_source_fails)
{
  EXPECT_FALSE(FileSystem::rename("does_not_exist.txt", "target.txt"));
  EXPECT_FALSE(exists("does_not_exist.txt"));
  EXPECT_FALSE(exists("target.txt"));
}

TEST_F(FileSystemPhysFS, rename_overwrites_existing_target)
{
  write("a.txt", "from a");
  write("b.txt", "from b");
  EXPECT_TRUE(FileSystem::rename("a.txt", "b.txt"));
  EXPECT_FALSE(exists("a.txt"));
  EXPECT_EQ("from a", read("b.txt"));
}

/* EOF */
