struct type_12 {
    member: f32,
    member_1: f32,
    member_2: f32,
    member_3: f32,
    member_4: f32,
    member_5: f32,
    member_6: f32,
    member_7: f32,
    member_8: vec4<f32>,
    member_9: vec4<f32>,
    member_10: vec4<f32>,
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
    var phi_1889_: f32;
    var phi_1888_: f32;
    var phi_1887_: f32;
    var phi_1890_: vec3<f32>;

    let _e69 = global_2.member;
    let _e74 = global_3[0u];
    let _e77 = global_3[1u];
    let _e79 = vec2<u32>(u32(_e74), u32(_e77));
    let _e81 = global_2.member_3;
    if (_e81 > 0.5f) {
        let _e84 = textureLoad(global, bitcast<vec2<i32>>(_e79), 0i);
        phi_1889_ = _e84.z;
        phi_1888_ = _e84.y;
        phi_1887_ = _e84.x;
    } else {
        let _e88 = bitcast<vec2<i32>>(_e79);
        let _e90 = textureLoad(global, (_e88 + vec2<i32>(0i, -1i)), 0i);
        let _e92 = textureLoad(global, (_e88 + vec2<i32>(-1i, 0i)), 0i);
        let _e93 = textureLoad(global, _e88, 0i);
        let _e95 = textureLoad(global, (_e88 + vec2<i32>(1i, 0i)), 0i);
        let _e97 = textureLoad(global, (_e88 + vec2<i32>(0i, 1i)), 0i);
        let _e115 = min(min(_e90.x, min(_e92.x, _e95.x)), _e97.x);
        let _e118 = min(min(_e90.y, min(_e92.y, _e95.y)), _e97.y);
        let _e121 = min(min(_e90.z, min(_e92.z, _e95.z)), _e97.z);
        let _e124 = max(max(_e90.x, max(_e92.x, _e95.x)), _e97.x);
        let _e127 = max(max(_e90.y, max(_e92.y, _e95.y)), _e97.y);
        let _e130 = max(max(_e90.z, max(_e92.z, _e95.z)), _e97.z);
        let _e166 = (max(-0.1875f, min(max(max(-((min(_e115, _e93.x) * (0.25f / _e124))), ((1f - max(_e124, _e93.x)) * (1f / fma(4f, _e115, -4f)))), max(max(-((min(_e118, _e93.y) * (0.25f / _e127))), ((1f - max(_e127, _e93.y)) * (1f / fma(4f, _e118, -4f)))), max(-((min(_e121, _e93.z) * (0.25f / _e130))), ((1f - max(_e130, _e93.z)) * (1f / fma(4f, _e121, -4f)))))), 0f)) * bitcast<f32>(bitcast<u32>(exp2(-(_e69)))));
        let _e167 = fma(4f, _e166, 1f);
        let _e170 = bitcast<f32>((2129764351u - bitcast<u32>(_e167)));
        let _e173 = (_e170 * fma(-(_e170), _e167, 2f));
        phi_1889_ = (fma(_e166, (((_e90.z + _e92.z) + _e97.z) + _e95.z), _e93.z) * _e173);
        phi_1888_ = (fma(_e166, (((_e90.y + _e92.y) + _e97.y) + _e95.y), _e93.y) * _e173);
        phi_1887_ = (fma(_e166, (((_e90.x + _e92.x) + _e97.x) + _e95.x), _e93.x) * _e173);
    }
    let _e190 = phi_1889_;
    let _e192 = phi_1888_;
    let _e194 = phi_1887_;
    let _e195 = vec3<f32>(_e194, _e192, _e190);
    let _e197 = global_2.member_4;
    phi_1890_ = _e195;
    if (_e197 > 0.5f) {
        let _e199 = clamp(_e195, vec3<f32>(0f, 0f, 0f), vec3<f32>(1f, 1f, 1f));
        let _e205 = select(pow(((_e199 + vec3<f32>(0.055f, 0.055f, 0.055f)) * vec3<f32>(0.94786733f, 0.94786733f, 0.94786733f)), vec3<f32>(2.4f, 2.4f, 2.4f)), (_e199 * vec3<f32>(0.07739938f, 0.07739938f, 0.07739938f)), (_e199 <= vec3<f32>(0.04045f, 0.04045f, 0.04045f)));
        let _e207 = global_2.member_8;
        let _e211 = global_2.member_9;
        let _e215 = global_2.member_10;
        let _e219 = clamp(vec3<f32>(dot(_e207.xyz, _e205), dot(_e211.xyz, _e205), dot(_e215.xyz, _e205)), vec3<f32>(0f, 0f, 0f), vec3<f32>(1f, 1f, 1f));
        phi_1890_ = select(((pow(_e219, vec3<f32>(0.41666666f, 0.41666666f, 0.41666666f)) * 1.055f) - vec3<f32>(0.055f, 0.055f, 0.055f)), (_e219 * 12.92f), (_e219 <= vec3<f32>(0.0031308f, 0.0031308f, 0.0031308f)));
    }
    let _e227 = phi_1890_;
    global_4 = vec4<f32>(_e227.x, _e227.y, _e227.z, 1f);
    let _e233 = global_2.member_1;
    if (_e233 > 0.5f) {
        let _e235 = clamp(_e227, vec3<f32>(0f, 0f, 0f), vec3<f32>(1f, 1f, 1f));
        let _e244 = global_2.member_2;
        let _e248 = clamp((((mat3x3<f32>(vec3<f32>(0.6274f, 0.0691f, 0.0164f), vec3<f32>(0.3293f, 0.9195f, 0.088f), vec3<f32>(0.0433f, 0.0114f, 0.8956f)) * select(pow(((_e235 + vec3<f32>(0.055f, 0.055f, 0.055f)) * vec3<f32>(0.94786733f, 0.94786733f, 0.94786733f)), vec3<f32>(2.4f, 2.4f, 2.4f)), (_e235 * vec3<f32>(0.07739938f, 0.07739938f, 0.07739938f)), (_e235 <= vec3<f32>(0.04045f, 0.04045f, 0.04045f)))) * (100f * _e244)) * vec3<f32>(0.0001f, 0.0001f, 0.0001f)), vec3<f32>(0f, 0f, 0f), vec3<f32>(1f, 1f, 1f));
        let _e250 = pow(_e248.x, 0.15930176f);
        let _e256 = pow(_e248.y, 0.15930176f);
        let _e262 = pow(_e248.z, 0.15930176f);
        global_4 = vec4<f32>(pow((fma(18.851563f, _e250, 0.8359375f) / fma(18.6875f, _e250, 1f)), 78.84375f), pow((fma(18.851563f, _e256, 0.8359375f) / fma(18.6875f, _e256, 1f)), 78.84375f), pow((fma(18.851563f, _e262, 0.8359375f) / fma(18.6875f, _e262, 1f)), 78.84375f), 1f);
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
