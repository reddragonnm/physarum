#include <metal_stdlib>
using namespace metal;

struct Agent {
    float x;
    float y;
    float angle;
};

struct Uniforms {
    float time;
    float moveSpeed;
    float deltaTime;
    float evaporateSpeed;
    uint numAgents;
};

uint hash(uint state) {
    state ^= 2747636419u;
    state *= 2654435769u;
    state ^= state >> 16;
    state *= 2654435769u;
    state ^= state >> 16;
    state *= 2654435769u;
    return state;
}

float scaleToRange01(uint state) {
    return state / 4294967295.0f;
}

kernel void processTrail(
    texture2d<float, access::read_write> trailMap [[texture(0)]],
    constant Uniforms& u [[buffer(0)]],
    uint3 gid [[thread_position_in_grid]]
) {
    uint width = trailMap.get_width();
    uint height = trailMap.get_height();
    if (gid.x >= width || gid.y >= height) return;

    float4 originalValue = trailMap.read(gid.xy);
    float4 evaporatedValue = max(float4(0.0f), originalValue - u.evaporateSpeed * u.deltaTime);

    trailMap.write(evaporatedValue, gid.xy);
}

kernel void main0(
    texture2d<float, access::read_write> outTex [[texture(0)]],
    constant Uniforms& u [[buffer(0)]],
    device Agent* agents [[buffer(1)]],
    uint3 gid [[thread_position_in_grid]]
) {
    uint width = outTex.get_width();
    uint height = outTex.get_height();
    if (gid.x >= u.numAgents) return;

    Agent agent = agents[gid.x];

    // move agent
    float2 direction = float2(cos(agent.angle), sin(agent.angle));
    float2 newPos = float2(agent.x, agent.y) + direction * u.moveSpeed * u.deltaTime;

    if (newPos.x < 0 || newPos.x >= width || newPos.y < 0 || newPos.y >= height) {
        uint random = hash(agent.x * width + agent.y + hash(gid.x));

        newPos.x = clamp(newPos.x, 0.0, width - 1.0);
        newPos.y = clamp(newPos.y, 0.0, height - 1.0);
        agent.angle = scaleToRange01(random) * 2.0f * M_PI_F;
    }

    agent.x = newPos.x;
    agent.y = newPos.y;
    agents[gid.x] = agent;

    outTex.write(1, uint2(newPos.x, newPos.y));
}
