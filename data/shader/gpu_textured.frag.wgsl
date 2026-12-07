struct FragBlock {
    fragcoord2uv: mat3x3<f32>,
    backbuffer: f32,
    game_time: f32,
    animate: vec2<f32>,
    displacement_animate: vec2<f32>,
    is_displacement: i32,
    blur: i32,
}

@group(3) @binding(0)
var<uniform> unnamed: FragBlock;
var<private> var_color_1: vec4<f32>;
@group(2) @binding(0)
var diffuse_texture_texture: texture_2d<f32>;
@group(2) @binding(1)
var diffuse_texture_sampler: sampler;
var<private> var_uv_1: vec2<f32>;
var<private> gl_FragCoord_1: vec4<f32>;
@group(2) @binding(4)
var framebuffer_texture_texture: texture_2d<f32>;
@group(2) @binding(5)
var framebuffer_texture_sampler: sampler;
var<private> fragColor: vec4<f32>;
@group(2) @binding(2)
var displacement_texture_texture: texture_2d<f32>;
@group(2) @binding(3)
var displacement_texture_sampler: sampler;

fn main_1() {
    var color: vec4<f32>;
    var uv: vec2<f32>;
    var texel: vec2<f32>;
    var num: f32;
    var sum: vec4<f32>;
    var y: f32;
    var x: f32;
    var offset: vec2<f32>;
    var pixel: vec4<f32>;
    var displacement: vec2<f32>;
    var alpha: f32;
    var uv_1: vec2<f32>;
    var back_color: vec4<f32>;
    var color_1: vec4<f32>;
    var phi_30_: bool;
    var phi_38_: bool;

    let _e43 = unnamed.backbuffer;
    let _e44 = (_e43 == 0f);
    phi_30_ = _e44;
    if !(_e44) {
        let _e47 = unnamed.is_displacement;
        phi_30_ = (_e47 == 0i);
    }
    let _e50 = phi_30_;
    phi_38_ = _e50;
    if !(_e50) {
        let _e53 = unnamed.blur;
        phi_38_ = (_e53 != 0i);
    }
    let _e56 = phi_38_;
    if _e56 {
        let _e57 = var_color_1;
        let _e58 = var_uv_1;
        let _e60 = unnamed.animate;
        let _e62 = unnamed.game_time;
        let _e65 = textureSample(diffuse_texture_texture, diffuse_texture_sampler, (_e58 + (_e60 * _e62)));
        color = (_e57 * _e65);
        let _e68 = unnamed.blur;
        if (_e68 != 0i) {
            let _e71 = unnamed.fragcoord2uv;
            let _e72 = gl_FragCoord_1;
            uv = (_e71 * _e72.xyw).xy;
            let _e79 = unnamed.fragcoord2uv[0][0u];
            let _e83 = unnamed.fragcoord2uv[1][1u];
            texel = vec2<f32>(_e79, _e83);
            num = 0f;
            sum = vec4<f32>(0f, 0f, 0f, 0f);
            let _e86 = unnamed.blur;
            y = -(f32(_e86));
            loop {
                let _e89 = y;
                let _e91 = unnamed.blur;
                if (_e89 <= f32(_e91)) {
                    let _e95 = unnamed.blur;
                    x = -(f32(_e95));
                    loop {
                        let _e98 = x;
                        let _e100 = unnamed.blur;
                        if (_e98 <= f32(_e100)) {
                            let _e103 = x;
                            let _e104 = y;
                            let _e106 = texel;
                            offset = (vec2<f32>(_e103, _e104) * _e106);
                            let _e108 = uv;
                            let _e109 = offset;
                            let _e111 = textureSample(framebuffer_texture_texture, framebuffer_texture_sampler, (_e108 + _e109));
                            let _e112 = sum;
                            sum = (_e112 + _e111);
                            let _e114 = num;
                            num = (_e114 + 1f);
                            continue;
                        } else {
                            break;
                        }
                        continuing {
                            let _e116 = x;
                            x = (_e116 + 1f);
                        }
                    }
                    continue;
                } else {
                    break;
                }
                continuing {
                    let _e118 = y;
                    y = (_e118 + 1f);
                }
            }
            let _e120 = color;
            let _e122 = sum;
            let _e123 = num;
            let _e129 = color[3u];
            let _e131 = mix(_e120.xyz, ((_e122 / vec4(_e123)).xyz * 1.05f), vec3(_e129));
            fragColor = vec4<f32>(_e131.x, _e131.y, _e131.z, 1f);
        } else {
            let _e136 = color;
            fragColor = _e136;
        }
    } else {
        let _e137 = var_uv_1;
        let _e139 = unnamed.displacement_animate;
        let _e141 = unnamed.game_time;
        let _e144 = textureSample(displacement_texture_texture, displacement_texture_sampler, (_e137 + (_e139 * _e141)));
        pixel = _e144;
        let _e145 = pixel;
        displacement = ((_e145.xy - vec2<f32>(0.5f, 0.5f)) * 255f);
        let _e150 = pixel[3u];
        alpha = _e150;
        let _e152 = unnamed.fragcoord2uv;
        let _e153 = gl_FragCoord_1;
        let _e155 = displacement;
        let _e156 = alpha;
        let _e157 = (_e155 * _e156);
        uv_1 = (_e152 * (_e153.xyw + vec3<f32>(_e157.x, _e157.y, 0f))).xy;
        let _e165 = uv_1[0u];
        let _e167 = uv_1[1u];
        uv_1 = vec2<f32>(_e165, (1f - _e167));
        let _e170 = uv_1;
        let _e171 = textureSample(framebuffer_texture_texture, framebuffer_texture_sampler, _e170);
        back_color = _e171;
        let _e172 = var_color_1;
        let _e173 = var_uv_1;
        let _e175 = unnamed.animate;
        let _e177 = unnamed.game_time;
        let _e180 = textureSample(diffuse_texture_texture, diffuse_texture_sampler, (_e173 + (_e175 * _e177)));
        color_1 = (_e172 * _e180);
        let _e182 = color_1;
        let _e184 = back_color;
        let _e186 = alpha;
        let _e188 = mix(_e182.xyz, _e184.xyz, vec3(_e186));
        let _e190 = color_1[3u];
        fragColor = vec4<f32>(_e188.x, _e188.y, _e188.z, _e190);
    }
    return;
}

@fragment
fn main(@location(1) var_color: vec4<f32>, @location(0) var_uv: vec2<f32>, @builtin(position) gl_FragCoord: vec4<f32>) -> @location(0) vec4<f32> {
    var_color_1 = var_color;
    var_uv_1 = var_uv;
    gl_FragCoord_1 = gl_FragCoord;
    main_1();
    let _e7 = fragColor;
    return _e7;
}
