#include <metal_stdlib>
using namespace metal;

float toRadians(float degrees) {
    return degrees * (M_PI_F / 180.0f);
}

constant float moveSpeed          = 50.0f;
constant float turnSpeed          = 10.0f;
constant float sensorAngleSpacing = toRadians(30.0f); 
constant float sensorOffsetDst    = 35.0f;        
constant int   sensorSize         = 1;
constant float evaporateSpeed     = 0.5f;           
constant float diffuseSpeed       = 3.0f;          

struct Agent {
    float x;
    float y;
    float angle;
};

struct Uniforms {
    float time;
    float deltaTime;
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
    texture2d<float, access::read> texA [[texture(0)]],
    texture2d<float, access::read_write> texB [[texture(1)]],
    constant Uniforms& u [[buffer(0)]],
    uint3 gid [[thread_position_in_grid]]
) {
    uint width = texA.get_width();
    uint height = texA.get_height();
    if (gid.x >= width || gid.y >= height) return;

    float4 originalValue = texA.read(gid.xy);

    float4 sum = 0;
    for (int offsetX = -1; offsetX <= 1; offsetX++) {
        for (int offsetY = -1; offsetY <= 1; offsetY++) {
            int sampleX = gid.x + offsetX;
            int sampleY = gid.y + offsetY;

            if (sampleX >= 0 && sampleX < int(width) && sampleY >= 0 && sampleY < int(height)) {
                sum += texA.read(uint2(sampleX, sampleY));
            }
        }
    }

    float4 blurResult = sum / 9;
    float4 diffusedValue = mix(originalValue, blurResult, diffuseSpeed * u.deltaTime);
    float4 evaporatedValue = max(float4(0.0f), diffusedValue - evaporateSpeed * u.deltaTime);

    texB.write(evaporatedValue, gid.xy);
}

kernel void main0(
    texture2d<float, access::read_write> texA [[texture(0)]],
    constant Uniforms& u [[buffer(0)]],
    device Agent* agents [[buffer(1)]],
    uint3 gid [[thread_position_in_grid]]
) {
    uint width = texA.get_width();
    uint height = texA.get_height();
    if (gid.x >= u.numAgents) return;

    Agent agent = agents[gid.x];

    auto sense = [&](float sensorAngleOffset) {
        float sensorAngle = agent.angle + sensorAngleOffset;
        float2 sensorDir = float2(cos(sensorAngle), sin(sensorAngle));
        int2 sensorCentre = int2(agent.x, agent.y) + int2(sensorOffsetDst * sensorDir);
        float sum = 0;

        for (int offsetX = -sensorSize; offsetX <= sensorSize; offsetX++) {
            for (int offsetY = -sensorSize; offsetY <= sensorSize; offsetY++) {
                int sampleX = sensorCentre.x + offsetX;
                int sampleY = sensorCentre.y + offsetY;

                if (sampleX >= 0 && sampleX < int(width) && sampleY >= 0 && sampleY < int(height)) {
                    sum += texA.read(uint2(sampleX, sampleY)).x;
                }
            }
        }

        return sum;
    };

    uint random = hash(agent.x * width + agent.y + hash(gid.x));

    float weightForward = sense(0);
    float weightLeft = sense(sensorAngleSpacing);
    float weightRight = sense(-sensorAngleSpacing);

    float randomSteerStrength = scaleToRange01(random);

    // continue in same direction
    if (weightForward > weightLeft && weightForward > weightRight) {
        agent.angle += 0;
    }
    // turn randomly
    else if (weightForward < weightLeft && weightForward < weightRight) {
        agent.angle += (randomSteerStrength - 0.5f) * 2 * turnSpeed * u.deltaTime;
    }
    // turn right
    else if (weightRight > weightLeft) {
        agent.angle -= randomSteerStrength * 2 * turnSpeed * u.deltaTime;
    }
    // turn right
    else if (weightLeft > weightRight) {
        agent.angle += randomSteerStrength * 2 * turnSpeed * u.deltaTime;
    }

    // move agent
    float2 direction = float2(cos(agent.angle), sin(agent.angle));
    float2 newPos = float2(agent.x, agent.y) + direction * moveSpeed * u.deltaTime;

    if (newPos.x < 0 || newPos.x >= width || newPos.y < 0 || newPos.y >= height) {
        newPos.x = clamp(newPos.x, 0.0, width - 1.0);
        newPos.y = clamp(newPos.y, 0.0, height - 1.0);
        agent.angle = scaleToRange01(random) * 2.0f * M_PI_F;
    }

    agent.x = newPos.x;
    agent.y = newPos.y;
    agents[gid.x] = agent;

    texA.write(float4(1.0f), uint2(newPos.x, newPos.y));
}
