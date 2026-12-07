struct type_12 {
    member: f32,
    member_1: f32,
    member_2: f32,
    member_3: f32,
}

@group(2) @binding(0)
var global: texture_2d<f32>;
@group(2) @binding(1)
var global_1: sampler;
@group(3) @binding(0)
var<uniform> global_2: type_12;
var<private> global_3: vec4<f32>;
var<private> global_4: vec4<f32>;

fn function_() {
    let _e58 = global_2.member;
    let _e63 = global_3[0u];
    let _e66 = global_3[1u];
    let _e69 = bitcast<vec2<i32>>(vec2<u32>(u32(_e63), u32(_e66)));
    let _e71 = textureLoad(global, (_e69 + vec2<i32>(0i, -1i)), 0i);
    let _e73 = textureLoad(global, (_e69 + vec2<i32>(-1i, 0i)), 0i);
    let _e74 = textureLoad(global, _e69, 0i);
    let _e76 = textureLoad(global, (_e69 + vec2<i32>(1i, 0i)), 0i);
    let _e78 = textureLoad(global, (_e69 + vec2<i32>(0i, 1i)), 0i);
    let _e96 = min(min(_e71.x, min(_e73.x, _e76.x)), _e78.x);
    let _e99 = min(min(_e71.y, min(_e73.y, _e76.y)), _e78.y);
    let _e102 = min(min(_e71.z, min(_e73.z, _e76.z)), _e78.z);
    let _e105 = max(max(_e71.x, max(_e73.x, _e76.x)), _e78.x);
    let _e108 = max(max(_e71.y, max(_e73.y, _e76.y)), _e78.y);
    let _e111 = max(max(_e71.z, max(_e73.z, _e76.z)), _e78.z);
    let _e147 = (max(-0.1875f, min(max(max(-((min(_e96, _e74.x) * (0.25f / _e105))), ((1f - max(_e105, _e74.x)) * (1f / fma(4f, _e96, -4f)))), max(max(-((min(_e99, _e74.y) * (0.25f / _e108))), ((1f - max(_e108, _e74.y)) * (1f / fma(4f, _e99, -4f)))), max(-((min(_e102, _e74.z) * (0.25f / _e111))), ((1f - max(_e111, _e74.z)) * (1f / fma(4f, _e102, -4f)))))), 0f)) * bitcast<f32>(bitcast<u32>(exp2(-(_e58)))));
    let _e148 = fma(4f, _e147, 1f);
    let _e151 = bitcast<f32>((2129764351u - bitcast<u32>(_e148)));
    let _e154 = (_e151 * fma(-(_e151), _e148, 2f));
    let _e159 = (fma(_e147, (((_e71.x + _e73.x) + _e78.x) + _e76.x), _e74.x) * _e154);
    let _e164 = (fma(_e147, (((_e71.y + _e73.y) + _e78.y) + _e76.y), _e74.y) * _e154);
    let _e169 = (fma(_e147, (((_e71.z + _e73.z) + _e78.z) + _e76.z), _e74.z) * _e154);
    global_4 = vec4<f32>(_e159, _e164, _e169, 1f);
    let _e172 = global_2.member_1;
    if (_e172 > 0.5f) {
        let _e175 = clamp(vec3<f32>(_e159, _e164, _e169), vec3<f32>(0f, 0f, 0f), vec3<f32>(1f, 1f, 1f));
        let _e184 = global_2.member_2;
        let _e188 = clamp((((mat3x3<f32>(vec3<f32>(0.6274f, 0.0691f, 0.0164f), vec3<f32>(0.3293f, 0.9195f, 0.088f), vec3<f32>(0.0433f, 0.0114f, 0.8956f)) * select(pow(((_e175 + vec3<f32>(0.055f, 0.055f, 0.055f)) * vec3<f32>(0.94786733f, 0.94786733f, 0.94786733f)), vec3<f32>(2.4f, 2.4f, 2.4f)), (_e175 * vec3<f32>(0.07739938f, 0.07739938f, 0.07739938f)), (_e175 <= vec3<f32>(0.04045f, 0.04045f, 0.04045f)))) * (100f * _e184)) * vec3<f32>(0.0001f, 0.0001f, 0.0001f)), vec3<f32>(0f, 0f, 0f), vec3<f32>(1f, 1f, 1f));
        let _e190 = pow(_e188.x, 0.15930176f);
        let _e196 = pow(_e188.y, 0.15930176f);
        let _e202 = pow(_e188.z, 0.15930176f);
        global_4 = vec4<f32>(pow((fma(18.851563f, _e190, 0.8359375f) / fma(18.6875f, _e190, 1f)), 78.84375f), pow((fma(18.851563f, _e196, 0.8359375f) / fma(18.6875f, _e196, 1f)), 78.84375f), pow((fma(18.851563f, _e202, 0.8359375f) / fma(18.6875f, _e202, 1f)), 78.84375f), 1f);
    }
    return;
}

@fragment
fn main(@builtin(position) param: vec4<f32>) -> @location(0) vec4<f32> {
    global_3 = param;
    function_();
    let _e3 = global_4;
    return _e3;
}
