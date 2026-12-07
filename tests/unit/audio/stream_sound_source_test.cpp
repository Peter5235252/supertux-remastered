//  SuperTux
//  Copyright (C) 2026 SuperTux Development Team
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

#include <algorithm>
#include <cstring>
#include <memory>

#include "audio/sound_file.hpp"
#include "audio/sound_manager.hpp"
#include "audio/stream_sound_source.hpp"

namespace {

/** SoundFile that yields `total` bytes per pass, then end-of-file until
    reset() is called. total == 0 models a file that never produces data. */
class FakeSoundFile final : public SoundFile
{
public:
  FakeSoundFile(size_t total, int* resets) :
    m_total(total),
    m_pos(0),
    m_resets(resets)
  {
    m_channels = 1;
    m_rate = 22050;
    m_bits_per_sample = 16;
    m_size = total;
  }

  size_t read(void* buffer, size_t buffer_size) override
  {
    const size_t n = std::min(buffer_size, m_total - m_pos);
    std::memset(buffer, 0, n);
    m_pos += n;
    return n;
  }

  void reset() override
  {
    m_pos = 0;
    if (m_resets) ++*m_resets;
  }

private:
  size_t m_total;
  size_t m_pos;
  int* m_resets;
};

} // namespace

class StreamSoundSourceTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_manager = std::make_unique<SoundManager>();
    if (!m_manager->is_sound_enabled())
      GTEST_SKIP() << "no OpenAL device available (try ALSOFT_DRIVERS=null)";
  }

  std::unique_ptr<SoundManager> m_manager;
};

// A looping file that returns no data even right after reset() used to make
// the fill loop spin forever. Reaching the end of the test is the assertion;
// ctest's timeout catches a regression.
TEST_F(StreamSoundSourceTest, empty_looping_file_does_not_hang)
{
  int resets = 0;
  StreamSoundSource source;
  source.set_looping(true);
  source.set_sound_file(std::make_unique<FakeSoundFile>(0, &resets));
  source.update();

  EXPECT_LE(resets, 10) << "fill loop kept rewinding a file that has no data";
}

TEST_F(StreamSoundSourceTest, empty_non_looping_file_does_not_rewind)
{
  int resets = 0;
  StreamSoundSource source;
  source.set_looping(false);
  source.set_sound_file(std::make_unique<FakeSoundFile>(0, &resets));
  source.update();

  EXPECT_EQ(0, resets);
}

TEST_F(StreamSoundSourceTest, short_looping_file_is_rewound_to_fill_buffers)
{
  int resets = 0;
  StreamSoundSource source;
  source.set_looping(true);
  // Much shorter than one stream fragment, so filling has to loop it.
  source.set_sound_file(std::make_unique<FakeSoundFile>(1000, &resets));
  source.update();

  EXPECT_GT(resets, 0);
}

/* EOF */
