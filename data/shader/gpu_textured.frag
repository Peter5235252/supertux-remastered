// SuperTux-HD Vulkan backend: textured-quad fragment shader (SDL_GPU).
// Direct port of data/shader/shader330.frag: uniform samplers live in
// set 2 (bindings 0..2), scalar/vector uniforms in a set-1 block
// (std140: mat3 = 48B, then backbuffer/game_time/animate,
// displacement_animate/is_displacement/blur).
#version 450

#include "gpu_sampler.h"

DECLARE_SAMPLER2D(diffuse_texture, 0)
DECLARE_SAMPLER2D(displacement_texture, 1)
DECLARE_SAMPLER2D(framebuffer_texture, 2)

layout(set = 3, binding = 0) uniform FragBlock {
  mat3 fragcoord2uv;
  float backbuffer;
  float game_time;
  vec2 animate;
  vec2 displacement_animate;
  int is_displacement;
  int blur;
};

layout(location = 0) in vec2 var_uv;
layout(location = 1) in vec4 var_color;

layout(location = 0) out vec4 fragColor;

void main(void)
{
  if (backbuffer == 0.0 || is_displacement == 0 || blur != 0)
  {
    vec4 color = var_color * texture(SAMPLER2D(diffuse_texture), var_uv.st + (animate * game_time));
    if (blur != 0)
    {
      // SDL_GPU framebuffer coordinates and texture rows both start at
      // the top, so no y flip (unlike the GL shader).
      vec2 uv = (fragcoord2uv * gl_FragCoord.xyw).xy;
      vec2 texel = vec2(fragcoord2uv[0].x, fragcoord2uv[1].y);
      float num = 0.0;
      vec4 sum = vec4(0.0);

      for (float y = -float(blur); y <= float(blur); ++y)
      {
        for (float x = -float(blur); x <= float(blur); ++x)
        {
          vec2 offset = vec2(x, y) * texel;
          sum += texture(SAMPLER2D(framebuffer_texture), uv + offset);
          num++;
        }
      }

      fragColor = vec4(mix(color.rgb, (sum / num).rgb * 1.05, color.a), 1.0);
    }
    else
    {
      fragColor = color;
    }
  }
  else
  {
    vec4 pixel = texture(SAMPLER2D(displacement_texture), var_uv.st + (displacement_animate * game_time));
    vec2 displacement = (pixel.rg - vec2(0.5, 0.5)) * 255.0;
    float alpha = pixel.a;

    vec2 uv = (fragcoord2uv * (gl_FragCoord.xyw + vec3(displacement.xy * alpha, 0.0))).xy;
    uv = vec2(uv.x, 1.0 - uv.y);
    vec4 back_color = texture(SAMPLER2D(framebuffer_texture), uv);

    vec4 color = var_color * texture(SAMPLER2D(diffuse_texture), var_uv.st + (animate * game_time));
    fragColor = vec4(mix(color.rgb, back_color.rgb, alpha), color.a);
  }
}
