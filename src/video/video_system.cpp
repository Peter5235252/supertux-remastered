//  SuperTux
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

#include "video/video_system.hpp"

#include <assert.h>
#include <optional>
#include <config.h>
#include <iomanip>
#include <physfs.h>
#include <fmt/format.h>
#include <sstream>

#include "util/file_system.hpp"
#include "util/gettext.hpp"
#include "util/log.hpp"
#include "video/null/null_video_system.hpp"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <stdexcept>
#include "video/webgl/webgl_video_system.hpp"
#endif
#include "video/gpu/gpu_video_system.hpp"
#include "video/sdl_surface.hpp"
#include "video/sdl_surface_ptr.hpp"

#ifdef __EMSCRIPTEN__
// EM_JS defines non-static variables without a prior declaration.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-variable-declarations"

// The page decides before the module starts whether WebGPU is usable (see
// web/supertux-shell.html and docs/webgpu.md): window.__supertuxRenderer is
// "webgpu" or "webgl2".
EM_JS(int, supertux_js_wants_webgpu, (), {
  return window.__supertuxRenderer === 'webgpu' ? 1 : 0;
});

// A canvas that ever had a WebGPU context cannot hand out a WebGL context, so
// the fallback needs a fresh element with the same id and attributes.
EM_JS(void, supertux_js_replace_canvas, (), {
  const old = document.getElementById('canvas');
  if (!old) return;
  const fresh = old.cloneNode(false);
  old.replaceWith(fresh);
  if (typeof Module !== 'undefined') Module.canvas = fresh;
});

EM_JS(void, supertux_js_note_renderer, (const char* name, const char* reason), {
  const n = UTF8ToString(name);
  window.__supertuxActiveRenderer = n;
  if (window.supertux_rendererActive) window.supertux_rendererActive(n, UTF8ToString(reason));
  console.info('[superTux][renderer] ' + n + (UTF8ToString(reason) ? ' (' + UTF8ToString(reason) + ')' : ''));
});

// Waits for every shader/pipeline validation the page's WebGPU hook started
// and returns the number of errors; the messages are in
// window.__supertuxGpuErrors. Returns -1 if the hook is missing.
EM_ASYNC_JS(int, supertux_js_webgpu_error_count, (), {
  if (!window.__supertuxGpuPending) return -1;
  await Promise.all(window.__supertuxGpuPending);
  return window.__supertuxGpuErrors.length;
});

EM_JS(char*, supertux_js_webgpu_first_error, (), {
  const e = window.__supertuxGpuErrors && window.__supertuxGpuErrors[0];
  return stringToNewUTF8(e || '');
});

#pragma clang diagnostic pop
#endif

namespace {

#ifdef __EMSCRIPTEN__

std::unique_ptr<VideoSystem>
create_web_video_system()
{
  std::string reason;
  if (supertux_js_wants_webgpu())
  {
    try
    {
      auto gpu = std::make_unique<GPUVideoSystem>();
      gpu->create_all_pipelines();
      if (supertux_js_webgpu_error_count() != 0)
      {
        char* message = supertux_js_webgpu_first_error();
        const std::string text = message;
        free(message);
        throw std::runtime_error("WebGPU validation failed: " + text);
      }
      supertux_js_note_renderer("webgpu", "");
      return gpu;
    }
    catch (const std::exception& err)
    {
      reason = err.what();
      log_warning << "WebGPU renderer failed, falling back to WebGL 2: " << reason << std::endl;
      supertux_js_replace_canvas();
    }
  }
  else
  {
    reason = "WebGPU not selected by the page";
  }

  auto webgl = std::make_unique<WebGLVideoSystem>();
  supertux_js_note_renderer("webgl2", reason.c_str());
  return webgl;
}

/// Display name of the browser renderer in use.
std::string
web_backend_display_name()
{
  if (dynamic_cast<GPUVideoSystem*>(VideoSystem::current()))
    return "WebGPU";
  return "WebGL 2";
}

#else

/// Display name of the native SDL_GPU backend actually in use.
std::string
gpu_backend_display_name()
{
  if (auto* gpu = dynamic_cast<GPUVideoSystem*>(VideoSystem::current()))
  {
    if (SDL_GPUDevice* device = gpu->get_gpu_device())
    {
      const std::string driver = SDL_GetGPUDeviceDriver(device);
      if (driver == "metal")
        return "Metal";
      if (driver == "direct3d12")
        return "DirectX 12";
      if (driver == "vulkan")
        return "Vulkan";
    }
  }
#if defined(__APPLE__)
  return "Metal";
#elif defined(_WIN32)
  return "DirectX 12";
#else
  return "Vulkan";
#endif
}
#endif

} // namespace

std::unique_ptr<VideoSystem>
VideoSystem::create(VideoSystem::Enum video_system)
{
  switch (video_system)
  {
    case VIDEO_GPU:
#ifdef __EMSCRIPTEN__
      return create_web_video_system();
#else
      return std::make_unique<GPUVideoSystem>();
#endif

    case VIDEO_NULL:
      return std::make_unique<NullVideoSystem>();

    default:
      log_fatal << "invalid video system in config" << std::endl;
      assert(false);
      return {};
  }
}

VideoSystem::Enum
VideoSystem::get_video_system(const std::string &video)
{
  // Native builds use SDL_GPU; the WebAssembly build uses WebGPU or WebGL 2.
  // Legacy names map to VIDEO_GPU so existing configs keep working.
  if (video == "gpu" || video == "sdl" || video == "auto" ||
      video == "opengl_auto" || video == "opengl" || video == "opengl33" ||
      video == "opengl33core" || video == "opengl20")
  {
    return VIDEO_GPU;
  }
  else if (video == "null")
  {
    return VIDEO_NULL;
  }
  else
  {
    throw std::runtime_error("invalid VideoSystem::Enum, valid values are 'gpu' and 'null'");
  }
}

std::string
VideoSystem::get_video_string(VideoSystem::Enum video)
{
  switch (video)
  {
    case VIDEO_GPU:
      return "gpu";
    case VIDEO_NULL:
      return "null";
    default:
      log_fatal << "invalid video system in config" << std::endl;
      assert(false);
      return "gpu";
  }
}

std::vector<VideoSystem::Info>
VideoSystem::get_available_video_systems()
{
  std::vector<VideoSystem::Info> output;
#ifdef __EMSCRIPTEN__
  const std::string backend = web_backend_display_name();
  output.push_back({ VIDEO_GPU, backend,
    fmt::format(fmt::runtime(_("Hardware-accelerated browser renderer. Active backend: {}.")), backend) });
#else
  // Display the real native backend. The stored value remains VIDEO_GPU.
  const std::string backend = gpu_backend_display_name();
  output.push_back({ VIDEO_GPU, backend,
    fmt::format(fmt::runtime(_("Hardware-accelerated native SDL_GPU renderer with mipmapped texture filtering. Active backend: {}.")), backend) });
#endif
  return output;
}

void
VideoSystem::do_take_screenshot()
{
  SDLSurfacePtr surface = make_screenshot();
  if (!surface) {
    log_warning << "Creating the screenshot has failed" << std::endl;
    return;
  }

  const std::string screenshots_dir = "/screenshots";
  if (!PHYSFS_exists(screenshots_dir.c_str())) {
    if (!PHYSFS_mkdir(screenshots_dir.c_str())) {
      log_warning << "Creating '" << screenshots_dir << "' failed" << std::endl;
      return;
    }
  }

  auto find_filename = [&]() -> std::optional<std::string>
    {
      for (int num = 0; num < 1000000; ++num)
      {
        std::ostringstream oss;
        oss << "screenshot" << std::setw(6) << std::setfill('0') << num << ".png";
        const std::string screenshot_filename = FileSystem::join(screenshots_dir, oss.str());
        if (!PHYSFS_exists(screenshot_filename.c_str())) {
          #ifdef __clang__
            return std::move(screenshot_filename);
          #else
            return screenshot_filename;
          #endif
        }
      }
      return std::nullopt;
    };

  auto filename = find_filename();
  if (!filename)
  {
    log_info << "Failed to find filename to save screenshot" << std::endl;
  }
  else
  {
    if (SDLSurface::save_png(*surface, *filename)) {
      log_info << "Wrote screenshot to \"" << *filename << "\"" << std::endl;
    }
  }
}
