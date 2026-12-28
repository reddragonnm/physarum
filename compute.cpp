#define SDL_MAIN_USE_CALLBACKS // no while loop, handled by SDL
#include <SDL3/SDL_main.h>
#include <SDL3/SDL.h>

// the vertex input layout
struct Vertex {
    float x, y, z;      //vec3 position
    float r, g, b, a;   //vec4 color
};

// a list of vertices for triangle
static Vertex vertices[]{
    { 0.0f, 0.5f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f },     // top vertex
    { -0.5f, -0.5f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f },   // bottom left vertex
    { 0.5f, -0.5f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f }     // bottom right vertex
};

struct UniformBuffer {
    float time;
};

static UniformBuffer timeUniform{};

SDL_Window* window;
SDL_GPUDevice* device;
SDL_GPUBuffer* vertexBuffer;
SDL_GPUTransferBuffer* transferBuffer;
SDL_GPUGraphicsPipeline* graphicsPipeline;

// gives pointer to internal SDL pointer because arg passed by value, so appstate = new AppState() wouldn't work
// void** appstate = nullptr; (internal)
// char** is just list of strings arguments
SDL_AppResult SDL_AppInit(void** appstate, int argc, char** argv) {
    window = SDL_CreateWindow("Hello world", 800, 600, SDL_WINDOW_RESIZABLE);
    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, "metal");
    SDL_ClaimWindowForGPUDevice(device, window); // bind gpu to a window

    // ! Shaders
    // load the vertex shader code
    size_t vertexCodeSize;
    void* vertexCode{ SDL_LoadFile("shaders/vertex.metal", &vertexCodeSize) };

    // create the vertex shader
    SDL_GPUShaderCreateInfo vertexInfo{
        .code = static_cast<Uint8*>(vertexCode),
        .code_size = vertexCodeSize,
        .entrypoint = "main0",
        .format = SDL_GPU_SHADERFORMAT_MSL,
        .stage = SDL_GPU_SHADERSTAGE_VERTEX,
        .num_samplers = 0,
        .num_storage_buffers = 0,
        .num_storage_textures = 0,
        .num_uniform_buffers = 0
    };
    SDL_GPUShader* vertexShader{ SDL_CreateGPUShader(device, &vertexInfo) };
    SDL_free(vertexCode); // free the file

    // load fragment shader code
    size_t fragmentCodeSize;
    void* fragmentCode{ SDL_LoadFile("shaders/fragment.metal", &fragmentCodeSize) };

    // create fragment shader
    SDL_GPUShaderCreateInfo fragmentInfo{
        .code_size = fragmentCodeSize,
        .code = static_cast<Uint8*>(fragmentCode),
        .entrypoint = "main0",
        .format = SDL_GPU_SHADERFORMAT_MSL,
        .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
        .num_samplers = 0,
        .num_storage_textures = 0,
        .num_storage_buffers = 0,
        .num_uniform_buffers = 1,
    };
    SDL_GPUShader* fragmentShader{ SDL_CreateGPUShader(device, &fragmentInfo) };
    SDL_free(fragmentCode);

    // ! Graphics Pipeline
    // describe the vertex buffers
    // SDL_GPUVertexBufferDescription vertexBufferDesctiptions[1];
    // vertexBufferDesctiptions[0].slot = 0;
    // vertexBufferDesctiptions[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    // vertexBufferDesctiptions[0].instance_step_rate = 0;
    // vertexBufferDesctiptions[0].pitch = sizeof(Vertex);
    SDL_GPUVertexBufferDescription vertexBufferDescription{
        .slot = 0,
        .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX,
        .instance_step_rate = 0,
        .pitch = sizeof(Vertex)
    };

    // describe the vertex attribute
    SDL_GPUVertexAttribute vertexAttributes[2];

    // a_position
    vertexAttributes[0].buffer_slot = 0; // fetch data from the buffer at slot 0
    vertexAttributes[0].location = 0; // layout (location = 0) in shader
    vertexAttributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3; //vec3
    vertexAttributes[0].offset = 0; // start from the first byte from current buffer position

    // a_color
    vertexAttributes[1].buffer_slot = 0; // use buffer at slot 0
    vertexAttributes[1].location = 1; // layout (location = 1) in shader
    vertexAttributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4; // vec4
    vertexAttributes[1].offset = sizeof(float) * 3; // 4th float from current buffer position

    // describe the color target
    SDL_GPUColorTargetDescription colorTargetDescription{
        .format = SDL_GetGPUSwapchainTextureFormat(device, window)
    };

    SDL_GPUGraphicsPipelineCreateInfo pipelineInfo{
        .vertex_shader = vertexShader, // bind shaders
        .fragment_shader = fragmentShader,
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST, // draw triangles
        .vertex_input_state = {
            .num_vertex_buffers = 1,
            .vertex_buffer_descriptions = &vertexBufferDescription,

            .num_vertex_attributes = 2,
            .vertex_attributes = vertexAttributes
        },
        .target_info = {
            .num_color_targets = 1,
            .color_target_descriptions = &colorTargetDescription
        }
    };

    // create the pipeline
    graphicsPipeline = SDL_CreateGPUGraphicsPipeline(device, &pipelineInfo);

    // don't need to store the shaders after pipeline creation
    SDL_ReleaseGPUShader(device, vertexShader);
    SDL_ReleaseGPUShader(device, fragmentShader);

    // ! Buffers
    // create vertex buffer
    SDL_GPUBufferCreateInfo bufferInfo{
        .size = sizeof(vertices),
        .usage = SDL_GPU_BUFFERUSAGE_VERTEX
    };
    vertexBuffer = SDL_CreateGPUBuffer(device, &bufferInfo);

    // create transfer buffer to upload to vertex buffer
    SDL_GPUTransferBufferCreateInfo transferInfo{
        .size = sizeof(vertices),
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD
    };
    transferBuffer = SDL_CreateGPUTransferBuffer(device, &transferInfo);

    // map transfer buffer to pointer
    Vertex* data{ static_cast<Vertex*>(SDL_MapGPUTransferBuffer(device, transferBuffer, false)) };
    SDL_memcpy(data, vertices, sizeof(vertices));

    // unmap the pointer when you are done updating the transfer buffer
    SDL_UnmapGPUTransferBuffer(device, transferBuffer);

    // start a copy pass
    SDL_GPUCommandBuffer* commandBuffer{ SDL_AcquireGPUCommandBuffer(device) };
    SDL_GPUCopyPass* copyPass{ SDL_BeginGPUCopyPass(commandBuffer) };

    // where is the data
    SDL_GPUTransferBufferLocation location{
        .transfer_buffer = transferBuffer,
        .offset = 0 // start from the beginning
    };

    // where to upload the data
    SDL_GPUBufferRegion region{
        .buffer = vertexBuffer,
        .size = sizeof(vertices), // size of data in bytes
        .offset = 0 // begin writing from the first vertex
    };

    // upload the data
    SDL_UploadToGPUBuffer(copyPass, &location, &region, true);

    // end the copy pass
    SDL_EndGPUCopyPass(copyPass);
    SDL_SubmitGPUCommandBuffer(commandBuffer);

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) { // after initialisation can be just changed
    SDL_GPUCommandBuffer* commandBuffer{ SDL_AcquireGPUCommandBuffer(device) };

    SDL_GPUTexture* swapchainTexture;
    Uint32 width, height;
    SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer, window, &swapchainTexture, &width, &height);

    if (swapchainTexture) { // end frame early if swapchain texture not available
        // create color target
        SDL_GPUColorTargetInfo colorTargetInfo{
            .texture = swapchainTexture,
            .clear_color = { 240 / 255.0f, 240 / 255.0f, 240 / 255.0f, 255 / 255.0f },
            .load_op = SDL_GPU_LOADOP_CLEAR, // clear prev content, SDL_GPU_LOADOP_LOAD to keep 
            .store_op = SDL_GPU_STOREOP_STORE,
        };

        // begin render pass 
        SDL_GPURenderPass* renderPass{ SDL_BeginGPURenderPass(commandBuffer, &colorTargetInfo, 1, nullptr) };

        // bind the graphics pipeline
        SDL_BindGPUGraphicsPipeline(renderPass, graphicsPipeline);

        // bind vertex buffer
        SDL_GPUBufferBinding bufferBinding{
            .buffer = vertexBuffer,
            .offset = 0 // start from the first byte
        };
        SDL_BindGPUVertexBuffers(renderPass, 0, &bufferBinding, 1);

        timeUniform.time = SDL_GetTicksNS() / 1e9f; // time since app started in seconds
        SDL_PushGPUFragmentUniformData(commandBuffer, 0, &timeUniform, sizeof(UniformBuffer));

        // issue a draw call
        SDL_DrawGPUPrimitives(renderPass, 3, 1, 0, 0);

        // end the render pass
        SDL_EndGPURenderPass(renderPass);
    }

    // submit command buffer
    SDL_SubmitGPUCommandBuffer(commandBuffer);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    if (event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        return SDL_APP_SUCCESS;

    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    SDL_ReleaseGPUBuffer(device, vertexBuffer);
    SDL_ReleaseGPUTransferBuffer(device, transferBuffer);

    // release the pipeline
    SDL_ReleaseGPUGraphicsPipeline(device, graphicsPipeline);

    SDL_DestroyGPUDevice(device);
    SDL_DestroyWindow(window);
}
