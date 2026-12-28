#include <metal_stdlib>
using namespace metal;

struct Uniforms {
    float time;
};

// SDL3 Metal slot mapping for compute:
// texture(0) = first read-write storage texture
// buffer(0)  = first uniform buffer
kernel void main0(
    texture2d<float, access::read_write> outTex [[texture(0)]],
    constant Uniforms& u [[buffer(0)]],
    uint3 gid [[thread_position_in_grid]]
) {
    uint2 size = uint2(outTex.get_width(), outTex.get_height());
    if (gid.x >= size.x || gid.y >= size.y) return;

    float2 uv = float2(gid.xy) / float2(size);
    float3 col = 0.5f + 0.5f * cos(u.time + uv.xyx + float3(0, 2, 4));
    outTex.write(float4(col, 1.0f), gid.xy);
}
