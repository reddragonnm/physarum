#include <vector>

#define SDL_MAIN_USE_CALLBACKS // no while loop, handled by SDL
#include <SDL3/SDL_main.h>
#include <SDL3/SDL.h>

constexpr unsigned int numAgents{ 10'000 };

struct UniformBuffer {
    float time;
    float moveSpeed;
    float deltaTime;
    float evaporateSpeed;
    unsigned int numAgents;
};
static Uint64 lastTime{ 0 };
static UniformBuffer uniforms{
    .moveSpeed = 100.f,
    .evaporateSpeed = 1.0f,
    .numAgents = numAgents,
};

struct Agent {
    float x;
    float y;
    float angle;
};

constexpr int width{ 1280 };
constexpr int height{ 720 };

SDL_Window* window;
SDL_GPUDevice* device;
SDL_GPUComputePipeline* computePipeline;
SDL_GPUComputePipeline* processPipeline;
SDL_GPUTexture* computeTexture;
SDL_GPUBuffer* agentBuffer;

SDL_AppResult SDL_AppInit(void** appstate, int argc, char** argv) {
    window = SDL_CreateWindow("Hello world", width, height, SDL_WINDOW_RESIZABLE);
    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, "metal");
    SDL_ClaimWindowForGPUDevice(device, window); // bind gpu to a window

    // ! Agents
    std::vector<Agent> agents;
    for (int i{ 0 }; i < numAgents; ++i) {
        agents.emplace_back(
            width / 2.f, // center x
            height / 2.f, // center y
            (static_cast<float>(i) / numAgents) * 6.283185f
        );
    }

    // create GPU storage buffer
    Uint32 bufferSize{ numAgents * sizeof(Agent) };
    SDL_GPUBufferCreateInfo bufferInfo{
        .usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE,
        .size = bufferSize
    };
    agentBuffer = SDL_CreateGPUBuffer(device, &bufferInfo);

    // upload data via transfer buffer
    SDL_GPUTransferBufferCreateInfo transferInfo{
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = bufferSize
    };
    SDL_GPUTransferBuffer* transferBuffer{ SDL_CreateGPUTransferBuffer(device, &transferInfo) };

    void* mapped{ SDL_MapGPUTransferBuffer(device, transferBuffer, false) };
    SDL_memcpy(mapped, agents.data(), bufferSize);
    SDL_UnmapGPUTransferBuffer(device, transferBuffer);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
    SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(cmd);

    SDL_GPUTransferBufferLocation src{ .transfer_buffer = transferBuffer, .offset = 0 };
    SDL_GPUBufferRegion dst{ .buffer = agentBuffer, .offset = 0, .size = bufferSize };
    SDL_UploadToGPUBuffer(copyPass, &src, &dst, false);

    SDL_EndGPUCopyPass(copyPass);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(device, transferBuffer);

    // ! Texture
    SDL_GPUTextureCreateInfo texInfo{
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = width,
        .height = height,
        .layer_count_or_depth = 1,
        .num_levels = 1
    };
    computeTexture = SDL_CreateGPUTexture(device, &texInfo);

    // ! Compute Pipeline
    size_t computeCodeSize;
    void* computeCode{ SDL_LoadFile("shaders/compute.metal", &computeCodeSize) };

    SDL_GPUComputePipelineCreateInfo computeInfo{
        .code_size = computeCodeSize,
        .code = static_cast<Uint8*>(computeCode),
        .entrypoint = "main0",
        .format = SDL_GPU_SHADERFORMAT_MSL,
        .num_samplers = 0,
        .num_readonly_storage_textures = 0,
        .num_readonly_storage_buffers = 0,
        .num_readwrite_storage_textures = 1, // matches outTex
        .num_readwrite_storage_buffers = 1,
        .num_uniform_buffers = 1,            // matches Uniforms
        .threadcount_x = 16,
        .threadcount_y = 1,
        .threadcount_z = 1
    };
    computePipeline = SDL_CreateGPUComputePipeline(device, &computeInfo);

    SDL_GPUComputePipelineCreateInfo processInfo{
    .code_size = computeCodeSize,
    .code = static_cast<Uint8*>(computeCode),
    .entrypoint = "processTrail", // matches the new kernel name
    .format = SDL_GPU_SHADERFORMAT_MSL,
    .num_samplers = 0,
    .num_readonly_storage_textures = 0,
    .num_readonly_storage_buffers = 0,
    .num_readwrite_storage_textures = 1, // trailMap
    .num_readwrite_storage_buffers = 0,  // no agents buffer needed here
    .num_uniform_buffers = 1,
    .threadcount_x = 8,
    .threadcount_y = 8,
    .threadcount_z = 1
    };
    processPipeline = SDL_CreateGPUComputePipeline(device, &processInfo);
    SDL_free(computeCode); // free once after creating both pipelines

    lastTime = SDL_GetTicksNS();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    SDL_GPUCommandBuffer* commandBuffer{ SDL_AcquireGPUCommandBuffer(device) };

    SDL_GPUTexture* swapchainTexture;
    Uint32 width_, height_;
    SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer, window, &swapchainTexture, &width_, &height_);

    if (swapchainTexture) {
        Uint64 currentTime = SDL_GetTicksNS();
        float deltaTime = (currentTime - lastTime) / 1e9f; // nanoseconds to seconds
        lastTime = currentTime;
        // clamp deltaTime so agents don't teleport if you drag/resize the window
        if (deltaTime > 0.05f) deltaTime = 0.05f;
        uniforms.time = SDL_GetTicksNS() / 1e9f;
        uniforms.deltaTime = deltaTime;

        // ! Compute pass
        SDL_GPUStorageTextureReadWriteBinding rwTexBinding{
            .texture = computeTexture,
            .mip_level = 0,
            .layer = 0,
            .cycle = false // for trails persisting
        };

        SDL_GPUStorageBufferReadWriteBinding rwBufBinding{
            .buffer = agentBuffer,
            .cycle = false // agent positions persist
        };

        SDL_GPUComputePass* computePass = SDL_BeginGPUComputePass(
            commandBuffer,
            &rwTexBinding, 1,   // read-write textures
            &rwBufBinding, 1    // read-write buffers
        );

        SDL_BindGPUComputePipeline(computePass, computePipeline);
        SDL_PushGPUComputeUniformData(commandBuffer, 0, &uniforms, sizeof(UniformBuffer));

        Uint32 groupsX = (numAgents + 15) / 16;
        SDL_DispatchGPUCompute(computePass, groupsX, 1, 1);
        SDL_EndGPUComputePass(computePass);

        // ! Evaporate pass
        SDL_GPUStorageTextureReadWriteBinding trailBinding{
            .texture = computeTexture,
            .mip_level = 0,
            .layer = 0,
            .cycle = false
        };

        SDL_GPUComputePass* processPass = SDL_BeginGPUComputePass(
            commandBuffer,
            &trailBinding, 1,
            nullptr, 0
        );

        SDL_BindGPUComputePipeline(processPass, processPipeline);
        SDL_PushGPUComputeUniformData(commandBuffer, 0, &uniforms, sizeof(UniformBuffer));

        Uint32 groupsX2 = (width + 7) / 8;
        Uint32 groupsY2 = (height + 7) / 8;
        SDL_DispatchGPUCompute(processPass, groupsX2, groupsY2, 1);
        SDL_EndGPUComputePass(processPass);

        // ! Blit computeTexture straight to swapchainTexture
        SDL_GPUBlitInfo blitInfo{
            .source = {
                .texture = computeTexture,
                .w = width,
                .h = height
            },
            .destination = {
                .texture = swapchainTexture,
                .w = width_,
                .h = height_
            },
            .load_op = SDL_GPU_LOADOP_DONT_CARE,
            .filter = SDL_GPU_FILTER_LINEAR
        };
        SDL_BlitGPUTexture(commandBuffer, &blitInfo);
    }

    SDL_SubmitGPUCommandBuffer(commandBuffer);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    if (event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        return SDL_APP_SUCCESS;

    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    SDL_ReleaseGPUComputePipeline(device, computePipeline);
    SDL_ReleaseGPUComputePipeline(device, processPipeline);

    SDL_ReleaseGPUTexture(device, computeTexture);
    SDL_ReleaseGPUBuffer(device, agentBuffer);

    SDL_DestroyGPUDevice(device);
    SDL_DestroyWindow(window);
}
