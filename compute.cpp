#define SDL_MAIN_USE_CALLBACKS // no while loop, handled by SDL
#include <SDL3/SDL_main.h>
#include <SDL3/SDL.h>

struct UniformBuffer {
    float time;
};

static UniformBuffer timeUniform{};

SDL_Window* window;
SDL_GPUDevice* device;
SDL_GPUComputePipeline* computePipeline;
SDL_GPUTexture* computeTexture;

SDL_AppResult SDL_AppInit(void** appstate, int argc, char** argv) {
    window = SDL_CreateWindow("Hello world", 800, 600, SDL_WINDOW_RESIZABLE);
    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, "metal");
    SDL_ClaimWindowForGPUDevice(device, window); // bind gpu to a window

    // ! Texture
    SDL_GPUTextureCreateInfo texInfo{
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = 800,
        .height = 600,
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
        .num_readwrite_storage_buffers = 0,
        .num_uniform_buffers = 1,            // matches Uniforms
        .threadcount_x = 8,
        .threadcount_y = 8,
        .threadcount_z = 1
    };
    computePipeline = SDL_CreateGPUComputePipeline(device, &computeInfo);
    SDL_free(computeCode);

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    SDL_GPUCommandBuffer* commandBuffer{ SDL_AcquireGPUCommandBuffer(device) };

    SDL_GPUTexture* swapchainTexture;
    Uint32 width, height;
    SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer, window, &swapchainTexture, &width, &height);

    if (swapchainTexture) {
        // ! Compute pass
        SDL_GPUStorageTextureReadWriteBinding rwTexBinding{
            .texture = computeTexture,
            .mip_level = 0,
            .layer = 0,
            .cycle = true
        };

        SDL_GPUComputePass* computePass = SDL_BeginGPUComputePass(
            commandBuffer,
            &rwTexBinding, 1,   // read-write textures
            nullptr, 0          // read-write buffers
        );

        SDL_BindGPUComputePipeline(computePass, computePipeline);
        timeUniform.time = SDL_GetTicksNS() / 1e9f;
        SDL_PushGPUComputeUniformData(commandBuffer, 0, &timeUniform, sizeof(UniformBuffer));

        Uint32 groupsX = (800 + 7) / 8;
        Uint32 groupsY = (600 + 7) / 8;
        SDL_DispatchGPUCompute(computePass, groupsX, groupsY, 1);

        SDL_EndGPUComputePass(computePass);

        // ! Blit computeTexture straight to swapchainTexture
        SDL_GPUBlitInfo blitInfo{
            .source = {
                .texture = computeTexture,
                .w = 800,
                .h = 600
            },
            .destination = {
                .texture = swapchainTexture,
                .w = width,
                .h = height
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
    SDL_ReleaseGPUTexture(device, computeTexture);

    SDL_DestroyGPUDevice(device);
    SDL_DestroyWindow(window);
}
