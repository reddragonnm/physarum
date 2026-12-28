#include <metal_stdlib>
using namespace metal;

struct UniformBuffer {
    float time;
};

struct VertexOut {
    float4 position [[position]];
    float4 v_color;
};

fragment float4 main0(VertexOut in [[stage_in]], constant UniformBuffer& uniforms [[buffer(0)]]) {
    float pulse = 0.5 + 0.5 * sin(uniforms.time);
    return float4(in.v_color.rgb * pulse, in.v_color.a);
}
