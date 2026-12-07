struct gl_PerVertex {
    @builtin(position) gl_Position: vec4<f32>,
    gl_PointSize: f32,
    gl_ClipDistance: array<f32, 1>,
    gl_CullDistance: array<f32, 1>,
}

struct VertexOutput {
    @location(0) member: vec2<f32>,
    @location(1) member_1: vec4<f32>,
    @builtin(position) gl_Position: vec4<f32>,
}

var<private> var_uv: vec2<f32>;
var<private> in_uv_1: vec2<f32>;
var<private> var_color: vec4<f32>;
var<private> in_color_1: vec4<f32>;
var<private> unnamed: gl_PerVertex = gl_PerVertex(vec4<f32>(0f, 0f, 0f, 1f), 1f, array<f32, 1>(), array<f32, 1>());
var<private> in_pos_1: vec2<f32>;

fn main_1() {
    let _e10 = in_uv_1;
    var_uv = _e10;
    let _e11 = in_color_1;
    var_color = _e11;
    let _e12 = in_pos_1;
    unnamed.gl_Position = vec4<f32>(_e12.x, _e12.y, 0f, 1f);
    return;
}

@vertex
fn main(@location(1) in_uv: vec2<f32>, @location(2) in_color: vec4<f32>, @location(0) in_pos: vec2<f32>) -> VertexOutput {
    in_uv_1 = in_uv;
    in_color_1 = in_color;
    in_pos_1 = in_pos;
    main_1();
    let _e10 = var_uv;
    let _e11 = var_color;
    let _e12 = unnamed.gl_Position;
    return VertexOutput(_e10, _e11, _e12);
}
