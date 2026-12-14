using System.Numerics;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using SDL;
using static SDL.SDL3;
using static SDL.SDL3_ttf;

unsafe class Program
{
    struct AppState
    {
        public SDL_Window* Window;
        public SDL_GPUDevice* Gpu;
        public SDL_GPUGraphicsPipeline* Pipeline;
        public SDL_GPUSampler* Sampler;
        public TTF_TextEngine* TextEngine;
        public TTF_Font* Font;
        public TTF_Text* TextObj;
        public SDL_GPUBuffer* Vbo;
        public SDL_GPUBuffer* Ibo;
        public SDL_GPUTransferBuffer* TransferBuf;
    }

    const uint MaxVertices = 4096;
    const uint MaxIndices = 6144;

    static int Main(string[] args)
    {
        return SDL_EnterAppMainCallbacks(args.Length, null, &AppInit, &AppIterate, &AppEvent, &AppQuit);
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static SDL_AppResult AppInit(IntPtr* appstate, int argc, byte** argv)
    {
        if (!SDL_Init(SDL_InitFlags.SDL_INIT_VIDEO) || !TTF_Init())
            return SDL_AppResult.SDL_APP_FAILURE;

        var state = (AppState*)NativeMemory.AllocZeroed((nuint)sizeof(AppState));
        *appstate = (IntPtr)state;

        state->Window = SDL_CreateWindow("SDL3 GPU + TTF (Callbacks)", 1280, 720, SDL_WindowFlags.SDL_WINDOW_RESIZABLE);
        if (state->Window == null)
            return SDL_AppResult.SDL_APP_FAILURE;

        var formats = SDL_GPUShaderFormat.SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPUShaderFormat.SDL_GPU_SHADERFORMAT_DXIL;
        state->Gpu = SDL_CreateGPUDevice(formats, true, (byte*)null);
        if (state->Gpu == null)
            return SDL_AppResult.SDL_APP_FAILURE;

        SDL_ClaimWindowForGPUDevice(state->Gpu, state->Window);

        SDL_GPUShader* vertShader = LoadShader(state->Gpu, "Shaders/text.vert", SDL_GPUShaderStage.SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
        SDL_GPUShader* fragShader = LoadShader(state->Gpu, "Shaders/text.frag", SDL_GPUShaderStage.SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);

        SDL_GPUVertexBufferDescription* vbDesc = stackalloc SDL_GPUVertexBufferDescription[1];
        vbDesc[0] = new SDL_GPUVertexBufferDescription
        {
            slot = 0,
            pitch = (uint)(sizeof(float) * 4),
            input_rate = SDL_GPUVertexInputRate.SDL_GPU_VERTEXINPUTRATE_VERTEX
        };

        SDL_GPUVertexAttribute* attrs = stackalloc SDL_GPUVertexAttribute[2];
        attrs[0] = new SDL_GPUVertexAttribute { location = 0, buffer_slot = 0, format = SDL_GPUVertexElementFormat.SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offset = 0 };
        attrs[1] = new SDL_GPUVertexAttribute { location = 1, buffer_slot = 0, format = SDL_GPUVertexElementFormat.SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offset = (uint)(sizeof(float) * 2) };

        SDL_GPUColorTargetDescription* colorTarget = stackalloc SDL_GPUColorTargetDescription[1];
        colorTarget[0] = new SDL_GPUColorTargetDescription
        {
            format = SDL_GetGPUSwapchainTextureFormat(state->Gpu, state->Window),
            blend_state = new SDL_GPUColorTargetBlendState
            {
                enable_blend = true,
                src_color_blendfactor = SDL_GPUBlendFactor.SDL_GPU_BLENDFACTOR_SRC_ALPHA,
                dst_color_blendfactor = SDL_GPUBlendFactor.SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                color_blend_op = SDL_GPUBlendOp.SDL_GPU_BLENDOP_ADD,
                src_alpha_blendfactor = SDL_GPUBlendFactor.SDL_GPU_BLENDFACTOR_ONE,
                dst_alpha_blendfactor = SDL_GPUBlendFactor.SDL_GPU_BLENDFACTOR_ZERO,
                alpha_blend_op = SDL_GPUBlendOp.SDL_GPU_BLENDOP_ADD
            }
        };

        var pipelineInfo = new SDL_GPUGraphicsPipelineCreateInfo
        {
            vertex_shader = vertShader,
            fragment_shader = fragShader,
            primitive_type = SDL_GPUPrimitiveType.SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
            vertex_input_state = new SDL_GPUVertexInputState
            {
                vertex_buffer_descriptions = vbDesc,
                num_vertex_buffers = 1,
                vertex_attributes = attrs,
                num_vertex_attributes = 2,
            },
            target_info = new SDL_GPUGraphicsPipelineTargetInfo
            {
                color_target_descriptions = colorTarget,
                num_color_targets = 1,
            },
            //rasterizer_state = new SDL_GPURasterizerState
            //{
            //    fill_mode = SDL_GPUFillMode.SDL_GPU_FILLMODE_FILL,
            //},
        };

        state->Pipeline = SDL_CreateGPUGraphicsPipeline(state->Gpu, &pipelineInfo);
        SDL_ReleaseGPUShader(state->Gpu, vertShader);
        SDL_ReleaseGPUShader(state->Gpu, fragShader);

        var samplerInfo = new SDL_GPUSamplerCreateInfo
        {
            min_filter = SDL_GPUFilter.SDL_GPU_FILTER_LINEAR,
            mag_filter = SDL_GPUFilter.SDL_GPU_FILTER_LINEAR
        };
        state->Sampler = SDL_CreateGPUSampler(state->Gpu, &samplerInfo);

        state->TextEngine = TTF_CreateGPUTextEngine(state->Gpu);
        state->Font = TTF_OpenFont("Assets/font.ttf", 72.0f);
        state->TextObj = TTF_CreateText(state->TextEngine, state->Font, "Hello SDL3 Callbacks!", 0);

        var vboInfo = new SDL_GPUBufferCreateInfo { usage = SDL_GPUBufferUsageFlags.SDL_GPU_BUFFERUSAGE_VERTEX, size = MaxVertices * 16 };
        var iboInfo = new SDL_GPUBufferCreateInfo { usage = SDL_GPUBufferUsageFlags.SDL_GPU_BUFFERUSAGE_INDEX, size = MaxIndices * 4 };
        state->Vbo = SDL_CreateGPUBuffer(state->Gpu, &vboInfo);
        state->Ibo = SDL_CreateGPUBuffer(state->Gpu, &iboInfo);

        var transferInfo = new SDL_GPUTransferBufferCreateInfo
        {
            usage = SDL_GPUTransferBufferUsage.SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
            size = (MaxVertices * 16) + (MaxIndices * 4)
        };
        state->TransferBuf = SDL_CreateGPUTransferBuffer(state->Gpu, &transferInfo);

        return SDL_AppResult.SDL_APP_CONTINUE;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static SDL_AppResult AppEvent(IntPtr appstate, SDL_Event* @event)
    {
        if (@event->type == (uint)SDL_EventType.SDL_EVENT_QUIT)
            return SDL_AppResult.SDL_APP_SUCCESS;

        return SDL_AppResult.SDL_APP_CONTINUE;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static SDL_AppResult AppIterate(IntPtr appstate)
    {
        var state = (AppState*)appstate;
        float t = SDL_GetTicks() / 1000.0f;

        TTF_GPUAtlasDrawSequence* seq = TTF_GetGPUTextDrawData(state->TextObj);

        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(state->Gpu);
        SDL_GPUTexture* swapchainTex;
        uint w, h;

        if (SDL_WaitAndAcquireGPUSwapchainTexture(cmd, state->Window, &swapchainTex, &w, &h) && swapchainTex != null)
        {
            if (seq != null)
            {
                byte* mapped = (byte*)SDL_MapGPUTransferBuffer(state->Gpu, state->TransferBuf, true);
                uint vOffset = 0;
                uint iOffset = MaxVertices * 16;

                for (var s = seq; s != null; s = s->next)
                {
                    uint vBytes = (uint)(s->num_vertices * 16);
                    uint iBytes = (uint)(s->num_indices * 4);

                    for (int i = 0; i < s->num_vertices; i++)
                    {
                        float* dst = (float*)(mapped + vOffset + i * 16);
                        dst[0] = s->xy[i].x;
                        dst[1] = s->xy[i].y;
                        dst[2] = s->uv[i].x;
                        dst[3] = s->uv[i].y;
                    }

                    Buffer.MemoryCopy(s->indices, mapped + iOffset, iBytes, iBytes);
                    vOffset += vBytes;
                    iOffset += iBytes;
                }
                SDL_UnmapGPUTransferBuffer(state->Gpu, state->TransferBuf);

                SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(cmd);
                var srcV = new SDL_GPUTransferBufferLocation { transfer_buffer = state->TransferBuf, offset = 0 };
                var dstV = new SDL_GPUBufferRegion { buffer = state->Vbo, offset = 0, size = vOffset };
                SDL_UploadToGPUBuffer(copyPass, &srcV, &dstV, true);

                var srcI = new SDL_GPUTransferBufferLocation { transfer_buffer = state->TransferBuf, offset = MaxVertices * 16 };
                var dstI = new SDL_GPUBufferRegion { buffer = state->Ibo, offset = 0, size = iOffset - (MaxVertices * 16) };
                SDL_UploadToGPUBuffer(copyPass, &srcI, &dstI, true);
                SDL_EndGPUCopyPass(copyPass);
            }

            var colorTargetInfo = new SDL_GPUColorTargetInfo
            {
                texture = swapchainTex,
                clear_color = new SDL_FColor { r = 0.1f, g = 0.1f, b = 0.12f, a = 1.0f },
                load_op = SDL_GPULoadOp.SDL_GPU_LOADOP_CLEAR,
                store_op = SDL_GPUStoreOp.SDL_GPU_STOREOP_STORE
            };

            SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(cmd, &colorTargetInfo, 1, null);
            SDL_BindGPUGraphicsPipeline(renderPass, state->Pipeline);

            int textW = 0, textH = 0;
            TTF_GetTextSize(state->TextObj, &textW, &textH);

            Matrix4x4 mvp = Matrix4x4.CreateOrthographicOffCenter(-w / 2f, w / 2f, -h / 2f, h / 2f, -1f, 1f);
            mvp = Matrix4x4.Transpose(mvp);
            mvp = Matrix4x4.CreateTranslation(-textW / 2f, textH / 2f, 0f) * mvp;
            SDL_PushGPUVertexUniformData(cmd, 0, (nint)(&mvp), (uint)sizeof(Matrix4x4));

            Vector4 textColor = new Vector4(MathF.Sin(t), MathF.Cos(t), 0.5f, 1.0f);
            SDL_PushGPUFragmentUniformData(cmd, 0, (nint)(&textColor), (uint)sizeof(Vector4));
            var vBinding = new SDL_GPUBufferBinding { buffer = state->Vbo, offset = 0 };
            var iBinding = new SDL_GPUBufferBinding { buffer = state->Ibo, offset = 0 };
            SDL_BindGPUVertexBuffers(renderPass, 0, &vBinding, 1);
            SDL_BindGPUIndexBuffer(renderPass, &iBinding, SDL_GPUIndexElementSize.SDL_GPU_INDEXELEMENTSIZE_32BIT);
            uint curVOffset = 0;
            uint curIOffset = 0;
            for (var s = seq; s != null; s = s->next)
            {
                var texBinding = new SDL_GPUTextureSamplerBinding { texture = s->atlas_texture, sampler = state->Sampler };
                SDL_BindGPUFragmentSamplers(renderPass, 0, &texBinding, 1);
                SDL_DrawGPUIndexedPrimitives(renderPass, (uint)s->num_indices, 1, curIOffset, (int)curVOffset, 0);
                curVOffset += (uint)s->num_vertices;
                curIOffset += (uint)s->num_indices;
            }
            SDL_EndGPURenderPass(renderPass);
        }
        SDL_SubmitGPUCommandBuffer(cmd);
        return SDL_AppResult.SDL_APP_CONTINUE;
    }
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static void AppQuit(IntPtr appstate, SDL_AppResult result)
    {
        var state = (AppState*)appstate;
        if (state != null)
        {
            if (state->TextObj != null) TTF_DestroyText(state->TextObj);
            if (state->Font != null) TTF_CloseFont(state->Font);
            if (state->TextEngine != null) TTF_DestroyGPUTextEngine(state->TextEngine);
            if (state->TransferBuf != null) SDL_ReleaseGPUTransferBuffer(state->Gpu, state->TransferBuf);
            if (state->Vbo != null) SDL_ReleaseGPUBuffer(state->Gpu, state->Vbo);
            if (state->Ibo != null) SDL_ReleaseGPUBuffer(state->Gpu, state->Ibo);
            if (state->Sampler != null) SDL_ReleaseGPUSampler(state->Gpu, state->Sampler);
            if (state->Pipeline != null) SDL_ReleaseGPUGraphicsPipeline(state->Gpu, state->Pipeline);
            if (state->Window != null && state->Gpu != null) SDL_ReleaseWindowFromGPUDevice(state->Gpu, state->Window);
            if (state->Gpu != null) SDL_DestroyGPUDevice(state->Gpu);
            if (state->Window != null) SDL_DestroyWindow(state->Window);
            NativeMemory.Free(state);
        }
        TTF_Quit();
        SDL_Quit();
    }
    static SDL_GPUShader* LoadShader(SDL_GPUDevice* gpu, string basePath, SDL_GPUShaderStage stage, uint samplers, uint uniforms)
    {
        SDL_GPUShaderFormat supported = SDL_GetGPUShaderFormats(gpu);
        SDL_GPUShaderFormat format;
        string ext;
        if ((supported & SDL_GPUShaderFormat.SDL_GPU_SHADERFORMAT_DXIL) != 0)
        {
            format = SDL_GPUShaderFormat.SDL_GPU_SHADERFORMAT_DXIL;
            ext = ".dxil";
        }
        else
        {
            format = SDL_GPUShaderFormat.SDL_GPU_SHADERFORMAT_SPIRV;
            ext = ".spv";
        }
        byte[] code = File.ReadAllBytes(basePath + ext);
        fixed (byte* pCode = code)
        {
            byte* entry = (byte*)Marshal.StringToHGlobalAnsi("main");
            var info = new SDL_GPUShaderCreateInfo
            {
                code = pCode,
                code_size = (nuint)code.Length,
                entrypoint = entry,
                format = format,
                stage = stage,
                num_samplers = samplers,
                num_uniform_buffers = uniforms
            };
            var shader = SDL_CreateGPUShader(gpu, &info);
            Marshal.FreeHGlobal((IntPtr)entry);
            return shader;
        }
    }
}
