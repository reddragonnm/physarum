#include <metal_stdlib>
using namespace metal;

struct VertexIn {
    float3 a_position [[attribute(0)]];
    float4 a_color    [[attribute(1)]];
};

struct VertexOut {
    float4 position [[position]];
    float4 v_color;
};

vertex VertexOut main0(VertexIn in [[stage_in]]) {
    VertexOut out;
    out.position = float4(in.a_position, 1.0f);
    out.v_color  = in.a_color;
    return out;
}
