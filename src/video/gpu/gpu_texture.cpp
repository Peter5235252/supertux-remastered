//  SuperTux
//  Copyright (C) 2026 SuperTux-HD contributors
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

#include "video/gpu/gpu_texture.hpp"

#include <algorithm>
#include <cmath>

#include <SDL3/SDL.h>

#include "util/log.hpp"
#include "video/gpu/gpu_video_system.hpp"
#include "video/sampler.hpp"

namespace {

int
mip_level_count(int w, int h)
{
  // Based on the SMALLER dimension: every level must stay >= 1x1.
  // Using the larger dim (as before) creates zero-extent tail levels on
  // non-square textures, whose blits fail validation and leave garbage
  // that minified sampling can pick up.
  return static_cast<int>(std::floor(std::log2(static_cast<float>(std::min(w, h))))) + 1;
}

#ifdef __EMSCRIPTEN__
size_t
mip_chain_bytes(int w, int h, Uint32 levels)
{
  size_t total = 0;
  for (Uint32 i = 0; i < levels; ++i)
  {
    total += static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
    w = std::max(1, w / 2);
    h = std::max(1, h / 2);
  }
  return total;
}

/** Fills levels 1.. after the tightly packed RGBA8 level 0 at \p data with
    2x2 box-filtered averages (the same result a linear GPU downsample gives
    for even sizes; odd edges are clamped). */
void
fill_mip_chain(Uint8* data, int w, int h, Uint32 levels)
{
  const Uint8* src = data;
  Uint8* dst = data + static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
  for (Uint32 level = 1; level < levels; ++level)
  {
    const int dw = std::max(1, w / 2);
    const int dh = std::max(1, h / 2);
    for (int y = 0; y < dh; ++y)
    {
      const int y0 = std::min(2 * y, h - 1);
      const int y1 = std::min(2 * y + 1, h - 1);
      for (int x = 0; x < dw; ++x)
      {
        const int x0 = std::min(2 * x, w - 1);
        const int x1 = std::min(2 * x + 1, w - 1);
        const Uint8* p00 = src + (static_cast<size_t>(y0) * w + x0) * 4;
        const Uint8* p01 = src + (static_cast<size_t>(y0) * w + x1) * 4;
        const Uint8* p10 = src + (static_cast<size_t>(y1) * w + x0) * 4;
        const Uint8* p11 = src + (static_cast<size_t>(y1) * w + x1) * 4;
        Uint8* out = dst + (static_cast<size_t>(y) * dw + x) * 4;
        for (int c = 0; c < 4; ++c)
          out[c] = static_cast<Uint8>((p00[c] + p01[c] + p10[c] + p11[c] + 2) / 4);
      }
    }
    src = dst;
    dst += static_cast<size_t>(dw) * dh * 4;
    w = dw;
    h = dh;
  }
}
#endif

} // namespace

GPUTexture::GPUTexture(GPUVideoSystem* video_system, int width, int height, SDL_GPUTextureFormat format) :
  Texture(Sampler()),
  m_video_system(video_system),
  m_device(video_system->get_gpu_device()),
  m_handle(nullptr),
  m_sampler_handle(nullptr),
  m_texture_width(width),
  m_texture_height(height),
  m_image_width(width),
  m_image_height(height)
{
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = format;
  info.usage = static_cast<SDL_GPUTextureUsageFlags>(
    SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
  info.width = static_cast<Uint32>(width);
  info.height = static_cast<Uint32>(height);
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  info.sample_count = SDL_GPU_SAMPLECOUNT_1;
  m_handle = SDL_CreateGPUTexture(m_device, &info);
  if (!m_handle)
  {
    log_warning << "SDL_CreateGPUTexture failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
  }
  create_sampler();
}

GPUTexture::GPUTexture(GPUVideoSystem* video_system, const SDL_Surface& image, const Sampler& sampler) :
  Texture(sampler),
  m_video_system(video_system),
  m_device(video_system->get_gpu_device()),
  m_handle(nullptr),
  m_sampler_handle(nullptr),
  m_texture_width(image.w),
  m_texture_height(image.h),
  m_image_width(image.w),
  m_image_height(image.h)
{
  create_sampler();
  upload(image);
}

GPUTexture::~GPUTexture()
{
  // NOTE: m_sampler_handle is owned by the video system's shared cache;
  // never release it here (that double-frees and corrupts the heap).
  if (m_handle)
    SDL_ReleaseGPUTexture(m_device, m_handle);
}

void
GPUTexture::reload(const SDL_Surface& image)
{
  m_texture_width = image.w;
  m_texture_height = image.h;
  m_image_width = image.w;
  m_image_height = image.h;
  create_sampler();
  upload(image);
}

void
GPUTexture::create_sampler()
{
  // Shared cache: samplers are owned by the video system, never released
  // here. This keeps total sampler count in single digits (Vulkan caps
  // allocations, typically at 4000 — one per texture would exhaust it).
  const bool linear = (m_sampler.get_filter() != GL_NEAREST);
  m_sampler_handle = m_video_system->get_shared_sampler(
    linear, m_sampler.get_wrap_s(), m_sampler.get_wrap_t());
}

void
GPUTexture::upload(const SDL_Surface& image)
{
  if (m_handle)
  {
    SDL_ReleaseGPUTexture(m_device, m_handle);
    m_handle = nullptr;
  }

  // Normalize to RGBA32 (platform-independent R,G,B,A *byte* order) so
  // rows are tightly packed 4-byte pixels matching R8G8B8A8_UNORM.
  // NOTE: SDL_PIXELFORMAT_RGBA8888 is *word*-ordered (A,B,G,R bytes on
  // little-endian) and MUST NOT be used here - that exact mistake
  // rendered black as red and gold as magenta.
  SDL_Surface* converted = nullptr;
  const SDL_Surface* src = &image;
  if (image.format != SDL_PIXELFORMAT_RGBA32)
  {
    converted = SDL_ConvertSurface(const_cast<SDL_Surface*>(&image), SDL_PIXELFORMAT_RGBA32);
    if (!converted)
    {
      log_warning << "SDL_ConvertSurface failed: " << SDL_GetError() << std::endl;
      SDL_ClearError();
      return;
    }
    src = converted;
  }

  const int w = src->w;
  const int h = src->h;

  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  // COLOR_TARGET is required for SDL_GenerateMipmapsForGPUTexture.
  info.usage = static_cast<SDL_GPUTextureUsageFlags>(
    SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
  info.width = static_cast<Uint32>(w);
  info.height = static_cast<Uint32>(h);
  info.layer_count_or_depth = 1;
  info.num_levels = (w < 2 || h < 2) ? 1u :
    static_cast<Uint32>(mip_level_count(w, h));
  info.sample_count = SDL_GPU_SAMPLECOUNT_1;
  m_handle = SDL_CreateGPUTexture(m_device, &info);
  if (!m_handle)
  {
    log_warning << "SDL_CreateGPUTexture failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    if (converted)
      SDL_DestroySurface(converted);
    return;
  }

  SDL_GPUTransferBufferCreateInfo tb_info{};
  tb_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
#ifdef __EMSCRIPTEN__
  tb_info.size = static_cast<Uint32>(mip_chain_bytes(w, h, info.num_levels));
#else
  tb_info.size = static_cast<Uint32>(w * h * 4);
#endif
  SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(m_device, &tb_info);
  if (!transfer)
  {
    log_warning << "SDL_CreateGPUTransferBuffer failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    if (converted)
      SDL_DestroySurface(converted);
    return;
  }

  void* mapped = SDL_MapGPUTransferBuffer(m_device, transfer, false);
  if (!mapped)
  {
    log_warning << "SDL_MapGPUTransferBuffer failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    SDL_ReleaseGPUTransferBuffer(m_device, transfer);
    if (converted)
      SDL_DestroySurface(converted);
    return;
  }

  const Uint8* src_pixels = static_cast<const Uint8*>(src->pixels);
  const int src_pitch = src->pitch;
  const int dst_pitch = w * 4;
  if (src_pitch == dst_pitch)
  {
    memcpy(mapped, src_pixels, static_cast<size_t>(dst_pitch * h));
  }
  else
  {
    Uint8* dst_pixels = static_cast<Uint8*>(mapped);
    for (int y = 0; y < h; ++y)
      memcpy(dst_pixels + y * dst_pitch, src_pixels + y * src_pitch, dst_pitch);
  }
#ifdef __EMSCRIPTEN__
  // Mip levels 1.. follow level 0 in the transfer buffer.
  fill_mip_chain(static_cast<Uint8*>(mapped), w, h, info.num_levels);
#endif
  SDL_UnmapGPUTransferBuffer(m_device, transfer);
  if (converted)
    SDL_DestroySurface(converted);

#ifdef __EMSCRIPTEN__
  // Browser: every submit is a round trip to the GPU process and every fence
  // wait an Asyncify yield, so uploads are recorded into a shared command
  // buffer that the video system submits in batches (see flush_uploads()).
  SDL_GPUCommandBuffer* cmd = m_video_system->upload_command_buffer();
#else
  SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_device);
#endif
  if (!cmd)
  {
    log_warning << "SDL_AcquireGPUCommandBuffer failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    SDL_ReleaseGPUTransferBuffer(m_device, transfer);
    return;
  }

  SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(cmd);
#ifdef __EMSCRIPTEN__
  // The whole chain is copied from the CPU: SDL_GenerateMipmapsForGPUTexture
  // allocates a second full-size texture and renders one pass per level in
  // the WebGPU backend, which is too heavy for the thousands of textures the
  // game loads.
  Uint32 level_offset = 0;
  int level_w = w;
  int level_h = h;
  for (Uint32 level = 0; level < info.num_levels; ++level)
  {
    SDL_GPUTextureTransferInfo src_info{};
    src_info.transfer_buffer = transfer;
    src_info.offset = level_offset;
    src_info.pixels_per_row = static_cast<Uint32>(level_w);
    src_info.rows_per_layer = static_cast<Uint32>(level_h);
    SDL_GPUTextureRegion dst_region{};
    dst_region.texture = m_handle;
    dst_region.mip_level = level;
    dst_region.w = static_cast<Uint32>(level_w);
    dst_region.h = static_cast<Uint32>(level_h);
    dst_region.d = 1;
    SDL_UploadToGPUTexture(pass, &src_info, &dst_region, false);
    level_offset += static_cast<Uint32>(level_w * level_h * 4);
    level_w = std::max(1, level_w / 2);
    level_h = std::max(1, level_h / 2);
  }
  SDL_EndGPUCopyPass(pass);
#else
  SDL_GPUTextureTransferInfo src_info{};
  src_info.transfer_buffer = transfer;
  src_info.offset = 0;
  src_info.pixels_per_row = static_cast<Uint32>(w);
  src_info.rows_per_layer = static_cast<Uint32>(h);
  SDL_GPUTextureRegion dst_region{};
  dst_region.texture = m_handle;
  dst_region.mip_level = 0;
  dst_region.layer = 0;
  dst_region.x = 0;
  dst_region.y = 0;
  dst_region.z = 0;
  dst_region.w = static_cast<Uint32>(w);
  dst_region.h = static_cast<Uint32>(h);
  dst_region.d = 1;
  SDL_UploadToGPUTexture(pass, &src_info, &dst_region, false);
  SDL_EndGPUCopyPass(pass);

  // Single-level textures (e.g. 1x1 dummies) have nothing to generate;
  // SDL asserts on num_levels <= 1.
  if (info.num_levels > 1)
    SDL_GenerateMipmapsForGPUTexture(cmd, m_handle);
#endif

#ifdef __EMSCRIPTEN__
  // The backend keeps the transfer buffer alive until the submission is done.
  SDL_ReleaseGPUTransferBuffer(m_device, transfer);
  m_video_system->note_upload(static_cast<Uint32>(tb_info.size));
#else
  SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
  if (fence)
  {
    SDL_WaitForGPUFences(m_device, true, &fence, 1);
    SDL_ReleaseGPUFence(m_device, fence);
  }
  SDL_ReleaseGPUTransferBuffer(m_device, transfer);
#endif

  log_debug << "GPUTexture uploaded " << w << "x" << h
            << " (" << info.num_levels << " mip levels)" << std::endl;
}
