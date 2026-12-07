struct gl_PerVertex {
    @builtin(position) gl_Position: vec4<f32>,
    gl_PointSize: f32,
    gl_ClipDistance: array<f32, 1>,
    gl_CullDistance: array<f32, 1>,
}

struct VertexOutput {
    @location(0) member: vec2<f32>,
    @builtin(position) gl_Position: vec4<f32>,
}

var<private> gl_VertexIndex_1: i32;
var<private> var_uv: vec2<f32>;
var<private> unnamed: gl_PerVertex = gl_PerVertex(vec4<f32>(0f, 0f, 0f, 1f), 1f, array<f32, 1>(), array<f32, 1>());

fn main_1() {
    var x: f32;
    var y: f32;

    let _e12 = gl_VertexIndex_1;
    x = f32(((_e12 << u32(1i)) & 2i));
    let _e17 = gl_VertexIndex_1;
    y = f32((_e17 & 2i));
    let _e20 = x;
    let _e21 = y;
    var_uv = vec2<f32>(_e20, _e21);
    let _e23 = x;
    let _e26 = y;
    unnamed.gl_Position = vec4<f32>(((_e23 * 2f) - 1f), ((_e26 * 2f) - 1f), 0f, 1f);
    return;
}

@vertex
fn main(@builtin(vertex_index) gl_VertexIndex: u32) -> VertexOutput {
    gl_VertexIndex_1 = i32(gl_VertexIndex);
    main_1();
    let _e6 = var_uv;
    let _e7 = unnamed.gl_Position;
    return VertexOutput(_e6, _e7);
}
