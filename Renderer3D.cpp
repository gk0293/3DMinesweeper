#include "Renderer3D.h"
#include "Renderer3D.h"

#include <d2d1.h>
#include <dwrite.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <dxgi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

using namespace DirectX;

namespace Minesweeper3D
{
    namespace
    {
        template<typename T>
        void SafeRelease(T** value)
        {
            if (*value)
            {
                (*value)->Release();
                *value = nullptr;
            }
        }

        struct Vertex
        {
            XMFLOAT3 position;
            XMFLOAT3 normal;
            XMFLOAT2 uv;
        };

        struct ConstantBuffer
        {
            XMMATRIX world;
            XMMATRIX worldViewProj;
            XMFLOAT4 color;
            XMFLOAT4 lightDir;
        };

        struct PostVertex
        {
            XMFLOAT3 position;
            XMFLOAT2 uv;
        };

        struct PostProcessBuffer
        {
            XMFLOAT4 params0;
            XMFLOAT4 params1;
        };

        struct RendererState
        {
            HWND hwnd = nullptr;
            int width = 1280;
            int height = 720;
            bool initialized = false;
            HRESULT lastError = S_OK;

            ID3D11Device* device = nullptr;
            ID3D11DeviceContext* context = nullptr;
            IDXGISwapChain* swapChain = nullptr;
            ID3D11RenderTargetView* renderTargetView = nullptr;
            ID3D11Texture2D* depthBuffer = nullptr;
            ID3D11DepthStencilView* depthStencilView = nullptr;
            ID3D11VertexShader* vertexShader = nullptr;
            ID3D11PixelShader* pixelShader = nullptr;
            ID3D11InputLayout* inputLayout = nullptr;
            ID3D11Buffer* vertexBuffer = nullptr;
            ID3D11Buffer* indexBuffer = nullptr;
            ID3D11Buffer* pyramidVertexBuffer = nullptr;
            ID3D11Buffer* pyramidIndexBuffer = nullptr;
            ID3D11Buffer* constantBuffer = nullptr;
            ID3D11Buffer* postVertexBuffer = nullptr;
            ID3D11Buffer* postIndexBuffer = nullptr;
            ID3D11Buffer* postConstantBuffer = nullptr;
            ID3D11BlendState* alphaBlend = nullptr;
            ID3D11RasterizerState* rasterizerState = nullptr;
            ID3D11ShaderResourceView* tileTexture = nullptr;
            ID3D11ShaderResourceView* normalTexture = nullptr;
            ID3D11ShaderResourceView* detailTexture = nullptr;
            ID3D11SamplerState* samplerState = nullptr;
            ID3D11Texture2D* sceneTexture = nullptr;
            ID3D11RenderTargetView* sceneRenderTargetView = nullptr;
            ID3D11ShaderResourceView* sceneShaderResourceView = nullptr;
            ID3D11VertexShader* postVertexShader = nullptr;
            ID3D11PixelShader* postPixelShader = nullptr;
            ID3D11InputLayout* postInputLayout = nullptr;

            ID2D1Factory* d2dFactory = nullptr;
            ID2D1RenderTarget* d2dRenderTarget = nullptr;
            ID2D1SolidColorBrush* d2dBrush = nullptr;
            IDWriteFactory* dwriteFactory = nullptr;
            IDWriteTextFormat* textFormat = nullptr;
            IDWriteTextFormat* smallFormat = nullptr;
            IDWriteTextFormat* titleFormat = nullptr;
            IDWriteTextFormat* centerFormat = nullptr;
            IDWriteTextFormat* numberFormat = nullptr;

            XMMATRIX view;
            XMMATRIX projection;
            UINT cubeIndexCount = 36;
            UINT pyramidIndexCount = 18;
            UINT postIndexCount = 6;
        };

        RendererState g_renderer;

        HRESULT TraceRendererFailure(char const* step, HRESULT hr)
        {
            char buffer[256] = {};
            std::snprintf(buffer, sizeof(buffer), "Renderer initialization failed at %s (hr=0x%08X)\n", step, static_cast<unsigned int>(hr));
            OutputDebugStringA(buffer);
            g_renderer.lastError = hr;
            g_renderer.initialized = false;
            return hr;
        }

        HRESULT TraceShaderCompileFailure(char const* step, HRESULT hr, ID3DBlob* errorBlob)
        {
            TraceRendererFailure(step, hr);
            if (errorBlob && errorBlob->GetBufferPointer())
            {
                OutputDebugStringA(static_cast<char const*>(errorBlob->GetBufferPointer()));
                OutputDebugStringA("\n");
            }
            return hr;
        }

        bool HasCoreRenderResources()
        {
            return g_renderer.initialized
                && g_renderer.device
                && g_renderer.context
                && g_renderer.swapChain
                && g_renderer.sceneRenderTargetView
                && g_renderer.depthStencilView
                && g_renderer.renderTargetView
                && g_renderer.vertexShader
                && g_renderer.pixelShader
                && g_renderer.inputLayout
                && g_renderer.vertexBuffer
                && g_renderer.indexBuffer
                && g_renderer.constantBuffer
                && g_renderer.postVertexShader
                && g_renderer.postPixelShader
                && g_renderer.postInputLayout
                && g_renderer.postVertexBuffer
                && g_renderer.postIndexBuffer
                && g_renderer.postConstantBuffer
                && g_renderer.alphaBlend
                && g_renderer.rasterizerState
                && g_renderer.tileTexture
                && g_renderer.normalTexture
                && g_renderer.detailTexture
                && g_renderer.samplerState
                && g_renderer.sceneShaderResourceView;
        }

        const char* kVertexShader =
            "cbuffer PerObject : register(b0)"
            "{"
            "    matrix world;"
            "    matrix worldViewProj;"
            "    float4 color;"
            "    float4 lightDir;"
            "};"
            "struct VS_IN { float3 pos : POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0; };"
            "struct PS_IN { float4 pos : SV_POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0; };"
            "PS_IN main(VS_IN input)"
            "{"
            "    PS_IN output;"
            "    output.pos = mul(float4(input.pos, 1.0f), worldViewProj);"
            "    output.normal = normalize(mul(float4(input.normal, 0.0f), world).xyz);"
            "    output.uv = input.uv;"
            "    return output;"
            "}";

        const char* kPixelShader =
            "cbuffer PerObject : register(b0)"
            "{"
            "    matrix world;"
            "    matrix worldViewProj;"
            "    float4 color;"
            "    float4 lightDir;"
            "};"
            "Texture2D diffuseTex : register(t0);"
            "Texture2D normalTex : register(t1);"
            "Texture2D detailTex : register(t2);"
            "SamplerState diffuseSampler : register(s0);"
            "struct PS_IN { float4 pos : SV_POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0; };"
            "float4 main(PS_IN input) : SV_TARGET"
            "{"
            "    float3 mapN = normalize(normalTex.Sample(diffuseSampler, input.uv).xyz * 2.0f - 1.0f);"
            "    float3 n = normalize(mul(float4(mapN, 0.0f), world).xyz + input.normal * 0.35f);"
            "    float3 l = normalize(-lightDir.xyz);"
            "    float diffuse = saturate(dot(n, l));"
            "    float lighting = 0.25f + diffuse * 0.75f;"
            "    float4 tex = diffuseTex.Sample(diffuseSampler, input.uv);"
            "    float4 detail = detailTex.Sample(diffuseSampler, input.uv * 4.0f);"
            "    float3 albedo = tex.rgb * lerp(0.9f, 1.1f, detail.rgb);"
            "    return float4(color.rgb * albedo * lighting, color.a * tex.a);"
            "}";

        const char* kPostVertexShader =
            "struct VS_IN { float3 pos : POSITION; float2 uv : TEXCOORD0; };"
            "struct PS_IN { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };"
            "PS_IN main(VS_IN input)"
            "{"
            "    PS_IN output;"
            "    output.pos = float4(input.pos, 1.0f);"
            "    output.uv = input.uv;"
            "    return output;"
            "}";

        const char* kPostPixelShader =
            "cbuffer PostFx : register(b0)"
            "{"
            "    float4 params0;"
            "    float4 params1;"
            "};"
            "Texture2D sceneTex : register(t0);"
            "SamplerState sceneSampler : register(s0);"
            "struct PS_IN { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };"
            "float4 main(PS_IN input) : SV_TARGET"
            "{"
            "    float2 uv = input.uv;"
            "    float2 center = uv - 0.5f;"
            "    float dist = dot(center, center) * 2.2f;"
            "    float chroma = params0.z;"
            "    float2 offset = center * chroma * 0.01f;"
            "    float2 redUv = saturate(uv + offset);"
            "    float2 baseUv = saturate(uv);"
            "    float2 blueUv = saturate(uv - offset);"
            "    float3 col = float3("
            "        sceneTex.Sample(sceneSampler, redUv).r,"
            "        sceneTex.Sample(sceneSampler, baseUv).g,"
            "        sceneTex.Sample(sceneSampler, blueUv).b);"
            "    float vignette = saturate(1.0f - dist * params0.x);"
            "    col *= vignette;"
            "    col += params0.y * float3(0.16f, 0.02f, 0.04f);"
            "    float gray = dot(col, float3(0.299f, 0.587f, 0.114f));"
            "    col = lerp(col, gray.xxx, saturate(params0.w * 0.25f));"
            "    return float4(saturate(col), 1.0f);"
            "}";

        XMFLOAT4 Color(unsigned int value, float alpha = 1.0f)
        {
            float r = static_cast<float>((value >> 16) & 0xff) / 255.0f;
            float g = static_cast<float>((value >> 8) & 0xff) / 255.0f;
            float b = static_cast<float>(value & 0xff) / 255.0f;
            return XMFLOAT4(r, g, b, alpha);
        }

        D2D1_COLOR_F D2DColor(unsigned int value, float alpha = 1.0f)
        {
            float r = static_cast<float>((value >> 16) & 0xff) / 255.0f;
            float g = static_cast<float>((value >> 8) & 0xff) / 255.0f;
            float b = static_cast<float>(value & 0xff) / 255.0f;
            return D2D1::ColorF(r, g, b, alpha);
        }

        HRESULT CreateTextFormats()
        {
            HRESULT hr = S_OK;
            if (!g_renderer.dwriteFactory)
            {
                hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_renderer.dwriteFactory));
                if (FAILED(hr))
                {
                return TraceRendererFailure("D3D11CreateDeviceAndSwapChain", hr);
                }
            }

            if (!g_renderer.textFormat)
            {
                hr = g_renderer.dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 18.0f, L"zh-CN", &g_renderer.textFormat);
                if (FAILED(hr))
                {
                    return hr;
                }
            }
            if (!g_renderer.smallFormat)
            {
                hr = g_renderer.dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14.0f, L"zh-CN", &g_renderer.smallFormat);
                if (FAILED(hr))
                {
                    return hr;
                }
            }
            if (!g_renderer.titleFormat)
            {
                hr = g_renderer.dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 26.0f, L"zh-CN", &g_renderer.titleFormat);
                if (FAILED(hr))
                {
                    return hr;
                }
            }
            if (!g_renderer.centerFormat)
            {
                hr = g_renderer.dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"zh-CN", &g_renderer.centerFormat);
                if (FAILED(hr))
                {
                    return hr;
                }
                g_renderer.centerFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_renderer.centerFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            }
            if (!g_renderer.numberFormat)
            {
                hr = g_renderer.dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 26.0f, L"zh-CN", &g_renderer.numberFormat);
                if (FAILED(hr))
                {
                    return hr;
                }
                g_renderer.numberFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_renderer.numberFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            }
            return hr;
        }

        HRESULT CreateProceduralTexture()
        {
            unsigned int albedoPixels[16] =
            {
                0xffffffffu, 0xffdbeafeu, 0xffffffffu, 0xffdbeafeu,
                0xffdbeafeu, 0xffbfdbfeu, 0xffdbeafeu, 0xffbfdbfeu,
                0xffffffffu, 0xffdbeafeu, 0xffffffffu, 0xffdbeafeu,
                0xffdbeafeu, 0xffbfdbfeu, 0xffdbeafeu, 0xffbfdbfeu
            };
            unsigned int normalPixels[16] =
            {
                0xff7fa0ffu, 0xff80b8ffu, 0xff7fa0ffu, 0xff80b8ffu,
                0xff7088ffu, 0xff90d0ffu, 0xff7088ffu, 0xff90d0ffu,
                0xff7fa0ffu, 0xff80b8ffu, 0xff7fa0ffu, 0xff80b8ffu,
                0xff7088ffu, 0xff90d0ffu, 0xff7088ffu, 0xff90d0ffu
            };
            unsigned int detailPixels[16] =
            {
                0xffc8c8c8u, 0xfff0f0f0u, 0xffc8c8c8u, 0xfff0f0f0u,
                0xfff0f0f0u, 0xffa0a0a0u, 0xfff0f0f0u, 0xffa0a0a0u,
                0xffc8c8c8u, 0xfff0f0f0u, 0xffc8c8c8u, 0xfff0f0f0u,
                0xfff0f0f0u, 0xffa0a0a0u, 0xfff0f0f0u, 0xffa0a0a0u
            };

            auto createTexture = [&](unsigned int const* pixels, ID3D11ShaderResourceView** srv) -> HRESULT
            {
                D3D11_TEXTURE2D_DESC desc = {};
                desc.Width = 4;
                desc.Height = 4;
                desc.MipLevels = 1;
                desc.ArraySize = 1;
                desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.Usage = D3D11_USAGE_IMMUTABLE;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

                D3D11_SUBRESOURCE_DATA data = {};
                data.pSysMem = pixels;
                data.SysMemPitch = sizeof(unsigned int) * 4;

                ID3D11Texture2D* texture = nullptr;
                HRESULT hr = g_renderer.device->CreateTexture2D(&desc, &data, &texture);
                if (FAILED(hr))
                {
                    return hr;
                }

                hr = g_renderer.device->CreateShaderResourceView(texture, nullptr, srv);
                SafeRelease(&texture);
                return hr;
            };

            HRESULT hr = createTexture(albedoPixels, &g_renderer.tileTexture);
            if (FAILED(hr))
            {
                return hr;
            }
            hr = createTexture(normalPixels, &g_renderer.normalTexture);
            if (FAILED(hr))
            {
                return hr;
            }
            hr = createTexture(detailPixels, &g_renderer.detailTexture);
            if (FAILED(hr))
            {
                return hr;
            }

            D3D11_SAMPLER_DESC sampler = {};
            sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
            sampler.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
            sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
            sampler.MaxLOD = D3D11_FLOAT32_MAX;
            return g_renderer.device->CreateSamplerState(&sampler, &g_renderer.samplerState);
        }

        HRESULT CreateSceneRenderTarget()
        {
            D3D11_TEXTURE2D_DESC desc = {};
            desc.Width = static_cast<UINT>(g_renderer.width);
            desc.Height = static_cast<UINT>(g_renderer.height);
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

            HRESULT hr = g_renderer.device->CreateTexture2D(&desc, nullptr, &g_renderer.sceneTexture);
            if (FAILED(hr))
            {
                return hr;
            }
            hr = g_renderer.device->CreateRenderTargetView(g_renderer.sceneTexture, nullptr, &g_renderer.sceneRenderTargetView);
            if (FAILED(hr))
            {
                return hr;
            }
            return g_renderer.device->CreateShaderResourceView(g_renderer.sceneTexture, nullptr, &g_renderer.sceneShaderResourceView);
        }

        HRESULT CreateBackBufferResources()
        {
            ID3D11Texture2D* backBuffer = nullptr;
            IDXGISurface* dxgiSurface = nullptr;

            HRESULT hr = g_renderer.swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer));
            if (FAILED(hr))
            {
                return hr;
            }

            hr = g_renderer.device->CreateRenderTargetView(backBuffer, nullptr, &g_renderer.renderTargetView);
            if (FAILED(hr))
            {
                SafeRelease(&backBuffer);
                return hr;
            }

            D3D11_TEXTURE2D_DESC depthDesc = {};
            depthDesc.Width = static_cast<UINT>(g_renderer.width);
            depthDesc.Height = static_cast<UINT>(g_renderer.height);
            depthDesc.MipLevels = 1;
            depthDesc.ArraySize = 1;
            depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            depthDesc.SampleDesc.Count = 1;
            depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            hr = g_renderer.device->CreateTexture2D(&depthDesc, nullptr, &g_renderer.depthBuffer);
            if (FAILED(hr))
            {
                SafeRelease(&backBuffer);
                return hr;
            }

            hr = g_renderer.device->CreateDepthStencilView(g_renderer.depthBuffer, nullptr, &g_renderer.depthStencilView);
            if (FAILED(hr))
            {
                SafeRelease(&backBuffer);
                return hr;
            }

            if (!g_renderer.d2dFactory)
            {
                hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_renderer.d2dFactory);
                if (FAILED(hr))
                {
                    SafeRelease(&backBuffer);
                    return hr;
                }
            }

            hr = backBuffer->QueryInterface(__uuidof(IDXGISurface), reinterpret_cast<void**>(&dxgiSurface));
            if (FAILED(hr))
            {
                SafeRelease(&backBuffer);
                return hr;
            }

            FLOAT dpiX = 96.0f;
            FLOAT dpiY = 96.0f;
            D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED),
                dpiX,
                dpiY);

            hr = g_renderer.d2dFactory->CreateDxgiSurfaceRenderTarget(dxgiSurface, &props, &g_renderer.d2dRenderTarget);
            if (FAILED(hr))
            {
                SafeRelease(&dxgiSurface);
                SafeRelease(&backBuffer);
                return hr;
            }

            hr = g_renderer.d2dRenderTarget->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &g_renderer.d2dBrush);
            SafeRelease(&dxgiSurface);
            SafeRelease(&backBuffer);
            return hr;
        }

        void ReleaseBackBufferResources()
        {
            SafeRelease(&g_renderer.d2dBrush);
            SafeRelease(&g_renderer.d2dRenderTarget);
            SafeRelease(&g_renderer.depthStencilView);
            SafeRelease(&g_renderer.depthBuffer);
            SafeRelease(&g_renderer.renderTargetView);
            SafeRelease(&g_renderer.sceneShaderResourceView);
            SafeRelease(&g_renderer.sceneRenderTargetView);
            SafeRelease(&g_renderer.sceneTexture);
        }

        HRESULT CreateDeviceResources()
        {
            UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
            D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
            DXGI_SWAP_CHAIN_DESC desc = {};
            desc.BufferCount = 1;
            desc.BufferDesc.Width = g_renderer.width;
            desc.BufferDesc.Height = g_renderer.height;
            desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.OutputWindow = g_renderer.hwnd;
            desc.SampleDesc.Count = 1;
            desc.Windowed = TRUE;
            desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

            HRESULT hr = D3D11CreateDeviceAndSwapChain(
                nullptr,
                D3D_DRIVER_TYPE_HARDWARE,
                nullptr,
                flags,
                &featureLevel,
                1,
                D3D11_SDK_VERSION,
                &desc,
                &g_renderer.swapChain,
                &g_renderer.device,
                nullptr,
                &g_renderer.context);
            if (FAILED(hr))
            {
                return hr;
            }

            ID3DBlob* postVsBlob = nullptr;
            ID3DBlob* postPsBlob = nullptr;
            ID3DBlob* errorBlob = nullptr;
            hr = D3DCompile(kPostVertexShader, strlen(kPostVertexShader), nullptr, nullptr, nullptr, "main", "vs_4_0", 0, 0, &postVsBlob, &errorBlob);
            if (FAILED(hr))
            {
                TraceShaderCompileFailure("D3DCompile(kPostVertexShader)", hr, errorBlob);
                SafeRelease(&errorBlob);
                return hr;
            }
            hr = D3DCompile(kPostPixelShader, strlen(kPostPixelShader), nullptr, nullptr, nullptr, "main", "ps_4_0", 0, 0, &postPsBlob, &errorBlob);
            if (FAILED(hr))
            {
                SafeRelease(&postVsBlob);
                TraceShaderCompileFailure("D3DCompile(kPostPixelShader)", hr, errorBlob);
                SafeRelease(&errorBlob);
                return hr;
            }
            hr = g_renderer.device->CreateVertexShader(postVsBlob->GetBufferPointer(), postVsBlob->GetBufferSize(), nullptr, &g_renderer.postVertexShader);
            if (FAILED(hr))
            {
                SafeRelease(&postVsBlob);
                SafeRelease(&postPsBlob);
                return TraceRendererFailure("CreateVertexShader(post)", hr);
            }
            hr = g_renderer.device->CreatePixelShader(postPsBlob->GetBufferPointer(), postPsBlob->GetBufferSize(), nullptr, &g_renderer.postPixelShader);
            if (FAILED(hr))
            {
                SafeRelease(&postVsBlob);
                SafeRelease(&postPsBlob);
                return TraceRendererFailure("CreatePixelShader(post)", hr);
            }
            D3D11_INPUT_ELEMENT_DESC postInputDesc[] =
            {
                { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 }
            };
            hr = g_renderer.device->CreateInputLayout(postInputDesc, 2, postVsBlob->GetBufferPointer(), postVsBlob->GetBufferSize(), &g_renderer.postInputLayout);
            SafeRelease(&postVsBlob);
            SafeRelease(&postPsBlob);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateInputLayout(post)", hr);
            }

            ID3DBlob* vsBlob = nullptr;
            ID3DBlob* psBlob = nullptr;

            hr = D3DCompile(kVertexShader, strlen(kVertexShader), nullptr, nullptr, nullptr, "main", "vs_4_0", 0, 0, &vsBlob, &errorBlob);
            if (FAILED(hr))
            {
                TraceShaderCompileFailure("D3DCompile(kVertexShader)", hr, errorBlob);
                SafeRelease(&errorBlob);
                return hr;
            }
            hr = D3DCompile(kPixelShader, strlen(kPixelShader), nullptr, nullptr, nullptr, "main", "ps_4_0", 0, 0, &psBlob, &errorBlob);
            if (FAILED(hr))
            {
                SafeRelease(&vsBlob);
                TraceShaderCompileFailure("D3DCompile(kPixelShader)", hr, errorBlob);
                SafeRelease(&errorBlob);
                return hr;
            }

            hr = g_renderer.device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &g_renderer.vertexShader);
            if (FAILED(hr))
            {
                SafeRelease(&vsBlob);
                SafeRelease(&psBlob);
                return TraceRendererFailure("CreateVertexShader(main)", hr);
            }
            hr = g_renderer.device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &g_renderer.pixelShader);
            if (FAILED(hr))
            {
                SafeRelease(&vsBlob);
                SafeRelease(&psBlob);
                return TraceRendererFailure("CreatePixelShader(main)", hr);
            }

            D3D11_INPUT_ELEMENT_DESC inputDesc[] =
            {
                { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 }
            };
            hr = g_renderer.device->CreateInputLayout(inputDesc, 3, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &g_renderer.inputLayout);
            SafeRelease(&vsBlob);
            SafeRelease(&psBlob);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateInputLayout(main)", hr);
            }

            Vertex vertices[] =
            {
                { XMFLOAT3(-0.5f, -0.5f, -0.5f), XMFLOAT3(0, 0, -1), XMFLOAT2(0, 1) },
                { XMFLOAT3(-0.5f,  0.5f, -0.5f), XMFLOAT3(0, 0, -1), XMFLOAT2(0, 0) },
                { XMFLOAT3( 0.5f,  0.5f, -0.5f), XMFLOAT3(0, 0, -1), XMFLOAT2(1, 0) },
                { XMFLOAT3( 0.5f, -0.5f, -0.5f), XMFLOAT3(0, 0, -1), XMFLOAT2(1, 1) },
                { XMFLOAT3(-0.5f, -0.5f,  0.5f), XMFLOAT3(0, 0, 1), XMFLOAT2(0, 1) },
                { XMFLOAT3(-0.5f,  0.5f,  0.5f), XMFLOAT3(0, 0, 1), XMFLOAT2(0, 0) },
                { XMFLOAT3( 0.5f,  0.5f,  0.5f), XMFLOAT3(0, 0, 1), XMFLOAT2(1, 0) },
                { XMFLOAT3( 0.5f, -0.5f,  0.5f), XMFLOAT3(0, 0, 1), XMFLOAT2(1, 1) },
                { XMFLOAT3(-0.5f, -0.5f, -0.5f), XMFLOAT3(-1, 0, 0), XMFLOAT2(0, 1) },
                { XMFLOAT3(-0.5f, -0.5f,  0.5f), XMFLOAT3(-1, 0, 0), XMFLOAT2(1, 1) },
                { XMFLOAT3(-0.5f,  0.5f,  0.5f), XMFLOAT3(-1, 0, 0), XMFLOAT2(1, 0) },
                { XMFLOAT3(-0.5f,  0.5f, -0.5f), XMFLOAT3(-1, 0, 0), XMFLOAT2(0, 0) },
                { XMFLOAT3( 0.5f, -0.5f, -0.5f), XMFLOAT3(1, 0, 0), XMFLOAT2(0, 1) },
                { XMFLOAT3( 0.5f, -0.5f,  0.5f), XMFLOAT3(1, 0, 0), XMFLOAT2(1, 1) },
                { XMFLOAT3( 0.5f,  0.5f,  0.5f), XMFLOAT3(1, 0, 0), XMFLOAT2(1, 0) },
                { XMFLOAT3( 0.5f,  0.5f, -0.5f), XMFLOAT3(1, 0, 0), XMFLOAT2(0, 0) },
                { XMFLOAT3(-0.5f,  0.5f, -0.5f), XMFLOAT3(0, 1, 0), XMFLOAT2(0, 1) },
                { XMFLOAT3(-0.5f,  0.5f,  0.5f), XMFLOAT3(0, 1, 0), XMFLOAT2(0, 0) },
                { XMFLOAT3( 0.5f,  0.5f,  0.5f), XMFLOAT3(0, 1, 0), XMFLOAT2(1, 0) },
                { XMFLOAT3( 0.5f,  0.5f, -0.5f), XMFLOAT3(0, 1, 0), XMFLOAT2(1, 1) },
                { XMFLOAT3(-0.5f, -0.5f, -0.5f), XMFLOAT3(0, -1, 0), XMFLOAT2(0, 1) },
                { XMFLOAT3(-0.5f, -0.5f,  0.5f), XMFLOAT3(0, -1, 0), XMFLOAT2(0, 0) },
                { XMFLOAT3( 0.5f, -0.5f,  0.5f), XMFLOAT3(0, -1, 0), XMFLOAT2(1, 0) },
                { XMFLOAT3( 0.5f, -0.5f, -0.5f), XMFLOAT3(0, -1, 0), XMFLOAT2(1, 1) }
            };

            Vertex pyramidVertices[] =
            {
                { XMFLOAT3(0.0f, 0.7f, 0.0f), XMFLOAT3(0, 1, 0), XMFLOAT2(0.5f, 0.0f) },
                { XMFLOAT3(-0.6f, 0.0f, -0.6f), XMFLOAT3(-0.6f, 0.7f, -0.6f), XMFLOAT2(0.0f, 1.0f) },
                { XMFLOAT3(0.6f, 0.0f, -0.6f), XMFLOAT3(0.6f, 0.7f, -0.6f), XMFLOAT2(1.0f, 1.0f) },
                { XMFLOAT3(0.6f, 0.0f, 0.6f), XMFLOAT3(0.6f, 0.7f, 0.6f), XMFLOAT2(1.0f, 1.0f) },
                { XMFLOAT3(-0.6f, 0.0f, 0.6f), XMFLOAT3(-0.6f, 0.7f, 0.6f), XMFLOAT2(0.0f, 1.0f) },
                { XMFLOAT3(-0.6f, 0.0f, -0.6f), XMFLOAT3(0, -1, 0), XMFLOAT2(0.0f, 1.0f) },
                { XMFLOAT3(0.6f, 0.0f, -0.6f), XMFLOAT3(0, -1, 0), XMFLOAT2(1.0f, 1.0f) },
                { XMFLOAT3(0.6f, 0.0f, 0.6f), XMFLOAT3(0, -1, 0), XMFLOAT2(1.0f, 0.0f) },
                { XMFLOAT3(-0.6f, 0.0f, 0.6f), XMFLOAT3(0, -1, 0), XMFLOAT2(0.0f, 0.0f) }
            };

            unsigned short indices[] =
            {
                0,1,2, 0,2,3,
                4,6,5, 4,7,6,
                8,9,10, 8,10,11,
                12,15,14, 12,14,13,
                16,17,18, 16,18,19,
                20,23,22, 20,22,21
            };

            unsigned short pyramidIndices[] =
            {
                0,1,2,
                0,2,3,
                0,3,4,
                0,4,1,
                5,7,6,
                5,8,7
            };

            D3D11_BUFFER_DESC vbd = {};
            vbd.Usage = D3D11_USAGE_DEFAULT;
            vbd.ByteWidth = sizeof(vertices);
            vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA vdata = { vertices, 0, 0 };
            hr = g_renderer.device->CreateBuffer(&vbd, &vdata, &g_renderer.vertexBuffer);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBuffer(vertexBuffer)", hr);
            }

            D3D11_BUFFER_DESC pvbd = {};
            pvbd.Usage = D3D11_USAGE_DEFAULT;
            pvbd.ByteWidth = sizeof(pyramidVertices);
            pvbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA pvdata = { pyramidVertices, 0, 0 };
            hr = g_renderer.device->CreateBuffer(&pvbd, &pvdata, &g_renderer.pyramidVertexBuffer);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBuffer(pyramidVertexBuffer)", hr);
            }

            D3D11_BUFFER_DESC ibd = {};
            ibd.Usage = D3D11_USAGE_DEFAULT;
            ibd.ByteWidth = sizeof(indices);
            ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
            D3D11_SUBRESOURCE_DATA idata = { indices, 0, 0 };
            hr = g_renderer.device->CreateBuffer(&ibd, &idata, &g_renderer.indexBuffer);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBuffer(indexBuffer)", hr);
            }

            D3D11_BUFFER_DESC pibd = {};
            pibd.Usage = D3D11_USAGE_DEFAULT;
            pibd.ByteWidth = sizeof(pyramidIndices);
            pibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
            D3D11_SUBRESOURCE_DATA pidata = { pyramidIndices, 0, 0 };
            hr = g_renderer.device->CreateBuffer(&pibd, &pidata, &g_renderer.pyramidIndexBuffer);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBuffer(pyramidIndexBuffer)", hr);
            }

            D3D11_BUFFER_DESC cbd = {};
            cbd.Usage = D3D11_USAGE_DEFAULT;
            cbd.ByteWidth = sizeof(ConstantBuffer);
            cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            hr = g_renderer.device->CreateBuffer(&cbd, nullptr, &g_renderer.constantBuffer);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBuffer(constantBuffer)", hr);
            }

            PostVertex postVertices[] =
            {
                { XMFLOAT3(-1.0f, -1.0f, 0.0f), XMFLOAT2(0.0f, 1.0f) },
                { XMFLOAT3(-1.0f,  1.0f, 0.0f), XMFLOAT2(0.0f, 0.0f) },
                { XMFLOAT3( 1.0f,  1.0f, 0.0f), XMFLOAT2(1.0f, 0.0f) },
                { XMFLOAT3( 1.0f, -1.0f, 0.0f), XMFLOAT2(1.0f, 1.0f) }
            };
            unsigned short postIndices[] = { 0, 1, 2, 0, 2, 3 };

            D3D11_BUFFER_DESC postVbd = {};
            postVbd.Usage = D3D11_USAGE_DEFAULT;
            postVbd.ByteWidth = sizeof(postVertices);
            postVbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA postVData = { postVertices, 0, 0 };
            hr = g_renderer.device->CreateBuffer(&postVbd, &postVData, &g_renderer.postVertexBuffer);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBuffer(postVertexBuffer)", hr);
            }

            D3D11_BUFFER_DESC postIbd = {};
            postIbd.Usage = D3D11_USAGE_DEFAULT;
            postIbd.ByteWidth = sizeof(postIndices);
            postIbd.BindFlags = D3D11_BIND_INDEX_BUFFER;
            D3D11_SUBRESOURCE_DATA postIData = { postIndices, 0, 0 };
            hr = g_renderer.device->CreateBuffer(&postIbd, &postIData, &g_renderer.postIndexBuffer);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBuffer(postIndexBuffer)", hr);
            }

            D3D11_BUFFER_DESC postCbd = {};
            postCbd.Usage = D3D11_USAGE_DEFAULT;
            postCbd.ByteWidth = sizeof(PostProcessBuffer);
            postCbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            hr = g_renderer.device->CreateBuffer(&postCbd, nullptr, &g_renderer.postConstantBuffer);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBuffer(postConstantBuffer)", hr);
            }

            D3D11_BLEND_DESC blendDesc = {};
            blendDesc.RenderTarget[0].BlendEnable = TRUE;
            blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
            blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
            blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
            blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
            blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
            blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
            blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
            hr = g_renderer.device->CreateBlendState(&blendDesc, &g_renderer.alphaBlend);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBlendState", hr);
            }

            D3D11_RASTERIZER_DESC rs = {};
            rs.FillMode = D3D11_FILL_SOLID;
            rs.CullMode = D3D11_CULL_BACK;
            rs.DepthClipEnable = TRUE;
            hr = g_renderer.device->CreateRasterizerState(&rs, &g_renderer.rasterizerState);
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateRasterizerState", hr);
            }

            hr = CreateTextFormats();
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateTextFormats", hr);
            }
            hr = CreateProceduralTexture();
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateProceduralTexture", hr);
            }
            hr = CreateSceneRenderTarget();
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateSceneRenderTarget", hr);
            }
            hr = CreateBackBufferResources();
            if (FAILED(hr))
            {
                return TraceRendererFailure("CreateBackBufferResources", hr);
            }

            g_renderer.lastError = S_OK;
            g_renderer.initialized = true;
            return hr;
        }

        void DrawTextLine(std::wstring const& text, RectI const& rect, D2D1_COLOR_F color, IDWriteTextFormat* format)
        {
            if (!g_renderer.d2dRenderTarget || !g_renderer.d2dBrush)
            {
                return;
            }
            g_renderer.d2dBrush->SetColor(color);
            D2D1_RECT_F rf = D2D1::RectF(static_cast<float>(rect.left), static_cast<float>(rect.top), static_cast<float>(rect.right), static_cast<float>(rect.bottom));
            g_renderer.d2dRenderTarget->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), format, rf, g_renderer.d2dBrush);
        }

        void DrawOutlinedTextLine(std::wstring const& text, RectI const& rect, D2D1_COLOR_F fillColor, D2D1_COLOR_F outlineColor, IDWriteTextFormat* format, int outlineSize)
        {
            for (int oy = -outlineSize; oy <= outlineSize; ++oy)
            {
                for (int ox = -outlineSize; ox <= outlineSize; ++ox)
                {
                    if (ox == 0 && oy == 0)
                    {
                        continue;
                    }

                    RectI outlineRect =
                    {
                        rect.left + ox,
                        rect.top + oy,
                        rect.right + ox,
                        rect.bottom + oy
                    };
                    DrawTextLine(text, outlineRect, outlineColor, format);
                }
            }

            DrawTextLine(text, rect, fillColor, format);
        }

        void DrawPanel(RectI const& rect, D2D1_COLOR_F fill, D2D1_COLOR_F stroke)
        {
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(static_cast<float>(rect.left), static_cast<float>(rect.top), static_cast<float>(rect.right), static_cast<float>(rect.bottom)), 12.0f, 12.0f);
            g_renderer.d2dBrush->SetColor(fill);
            g_renderer.d2dRenderTarget->FillRoundedRectangle(rr, g_renderer.d2dBrush);
            g_renderer.d2dBrush->SetColor(stroke);
            g_renderer.d2dRenderTarget->DrawRoundedRectangle(rr, g_renderer.d2dBrush, 1.4f);
        }

        D2D1_COLOR_F RarityColor(Rarity rarity)
        {
            switch (rarity)
            {
            case Rarity::Common: return D2DColor(0x9ad1d4);
            case Rarity::Rare: return D2DColor(0x4cc9f0);
            case Rarity::Epic: return D2DColor(0xb5179e);
            default: return D2DColor(0xf4d35e);
            }
        }

        D2D1_COLOR_F AdjacentNumberColor(int value)
        {
            switch (value)
            {
            case 1: return D2DColor(0x60a5fa);
            case 2: return D2DColor(0x34d399);
            case 3: return D2DColor(0xf97316);
            case 4: return D2DColor(0xa78bfa);
            case 5: return D2DColor(0xf43f5e);
            case 6: return D2DColor(0x22d3ee);
            case 7: return D2DColor(0xe5e7eb);
            case 8: return D2DColor(0xfde68a);
            default: return D2DColor(0xf8fafc);
            }
        }

        void UpdateCamera(GameState const& state)
        {
            float yaw = state.camera.yaw;
            float pitch = state.camera.pitch;
            float distance = state.camera.distance;
            XMVECTOR target = XMVectorSet(state.camera.targetX, 0.0f, state.camera.targetZ, 1.0f);
            XMVECTOR eye = XMVectorSet(
                state.camera.targetX + cosf(yaw) * cosf(pitch) * distance,
                sinf(pitch) * distance,
                state.camera.targetZ + sinf(yaw) * cosf(pitch) * distance,
                1.0f);
            XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
            g_renderer.view = XMMatrixLookAtLH(eye, target, up);
            float aspect = static_cast<float>(g_renderer.width) / static_cast<float>(g_renderer.height == 0 ? 1 : g_renderer.height);
            g_renderer.projection = XMMatrixPerspectiveFovLH(XM_PIDIV4, aspect, 0.1f, 200.0f);
        }

        void DrawCube(XMMATRIX const& world, XMFLOAT4 const& color)
        {
            ConstantBuffer cb;
            cb.world = XMMatrixTranspose(world);
            cb.worldViewProj = XMMatrixTranspose(world * g_renderer.view * g_renderer.projection);
            cb.color = color;
            cb.lightDir = XMFLOAT4(-0.4f, -1.0f, -0.2f, 0.0f);

            g_renderer.context->UpdateSubresource(g_renderer.constantBuffer, 0, nullptr, &cb, 0, 0);
            g_renderer.context->DrawIndexed(g_renderer.cubeIndexCount, 0, 0);
        }

        void SetupPipeline()
        {
            UINT stride = sizeof(Vertex);
            UINT offset = 0;
            g_renderer.context->IASetInputLayout(g_renderer.inputLayout);
            g_renderer.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            g_renderer.context->IASetVertexBuffers(0, 1, &g_renderer.vertexBuffer, &stride, &offset);
            g_renderer.context->IASetIndexBuffer(g_renderer.indexBuffer, DXGI_FORMAT_R16_UINT, 0);
            g_renderer.context->VSSetShader(g_renderer.vertexShader, nullptr, 0);
            g_renderer.context->PSSetShader(g_renderer.pixelShader, nullptr, 0);
            g_renderer.context->VSSetConstantBuffers(0, 1, &g_renderer.constantBuffer);
            g_renderer.context->PSSetConstantBuffers(0, 1, &g_renderer.constantBuffer);
            ID3D11ShaderResourceView* textures[] = { g_renderer.tileTexture, g_renderer.normalTexture, g_renderer.detailTexture };
            g_renderer.context->PSSetShaderResources(0, 3, textures);
            g_renderer.context->PSSetSamplers(0, 1, &g_renderer.samplerState);
            g_renderer.context->RSSetState(g_renderer.rasterizerState);
        }

        void DrawPostProcess(GameState const& state)
        {
            UINT stride = sizeof(PostVertex);
            UINT offset = 0;
            FLOAT clearColor[4] = { 0, 0, 0, 1 };
            g_renderer.context->OMSetRenderTargets(1, &g_renderer.renderTargetView, nullptr);
            g_renderer.context->ClearRenderTargetView(g_renderer.renderTargetView, clearColor);

            PostProcessBuffer buffer = {};
            buffer.params0 = XMFLOAT4(
                0.25f + state.postFxStrength * 0.45f,
                state.hitFlash,
                state.boss.active ? 0.8f + state.boss.damageFlash * 1.8f : state.postFxStrength * 0.6f,
                state.run.darkness ? 1.0f : 0.0f);
            buffer.params1 = XMFLOAT4(static_cast<float>(state.screenWidth), static_cast<float>(state.screenHeight), 0.0f, 0.0f);
            g_renderer.context->UpdateSubresource(g_renderer.postConstantBuffer, 0, nullptr, &buffer, 0, 0);

            g_renderer.context->IASetInputLayout(g_renderer.postInputLayout);
            g_renderer.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            g_renderer.context->IASetVertexBuffers(0, 1, &g_renderer.postVertexBuffer, &stride, &offset);
            g_renderer.context->IASetIndexBuffer(g_renderer.postIndexBuffer, DXGI_FORMAT_R16_UINT, 0);
            g_renderer.context->VSSetShader(g_renderer.postVertexShader, nullptr, 0);
            g_renderer.context->PSSetShader(g_renderer.postPixelShader, nullptr, 0);
            g_renderer.context->VSSetConstantBuffers(0, 1, &g_renderer.postConstantBuffer);
            g_renderer.context->PSSetConstantBuffers(0, 1, &g_renderer.postConstantBuffer);
            g_renderer.context->PSSetShaderResources(0, 1, &g_renderer.sceneShaderResourceView);
            g_renderer.context->PSSetSamplers(0, 1, &g_renderer.samplerState);
            g_renderer.context->DrawIndexed(g_renderer.postIndexCount, 0, 0);

            ID3D11ShaderResourceView* nullSrv[3] = { nullptr, nullptr, nullptr };
            g_renderer.context->PSSetShaderResources(0, 3, nullSrv);
        }

        void DrawPyramid(XMMATRIX const& world, XMFLOAT4 const& color)
        {
            UINT stride = sizeof(Vertex);
            UINT offset = 0;
            g_renderer.context->IASetVertexBuffers(0, 1, &g_renderer.pyramidVertexBuffer, &stride, &offset);
            g_renderer.context->IASetIndexBuffer(g_renderer.pyramidIndexBuffer, DXGI_FORMAT_R16_UINT, 0);
            ConstantBuffer cb;
            cb.world = XMMatrixTranspose(world);
            cb.worldViewProj = XMMatrixTranspose(world * g_renderer.view * g_renderer.projection);
            cb.color = color;
            cb.lightDir = XMFLOAT4(-0.4f, -1.0f, -0.2f, 0.0f);
            g_renderer.context->UpdateSubresource(g_renderer.constantBuffer, 0, nullptr, &cb, 0, 0);
            g_renderer.context->DrawIndexed(g_renderer.pyramidIndexCount, 0, 0);
            g_renderer.context->IASetVertexBuffers(0, 1, &g_renderer.vertexBuffer, &stride, &offset);
            g_renderer.context->IASetIndexBuffer(g_renderer.indexBuffer, DXGI_FORMAT_R16_UINT, 0);
        }

        void DrawBoard(GameState& state)
        {
            for (int y = 0; y < state.rows; ++y)
            {
                for (int x = 0; x < state.cols; ++x)
                {
                    float px = static_cast<float>(x) - state.cols * 0.5f + 0.5f;
                    float pz = static_cast<float>(y) - state.rows * 0.5f + 0.5f;
                    Cell const& cell = state.board[y * state.cols + x];

                    XMMATRIX shadow = XMMatrixScaling(0.92f, 0.02f, 0.92f) * XMMatrixTranslation(px, 0.01f, pz);
                    DrawCube(shadow, XMFLOAT4(0.0f, 0.0f, 0.0f, 0.22f));

                    float height = cell.revealed ? 0.12f : 0.85f;
                    XMFLOAT4 color = Color(0x2a9d8f, 1.0f);
                    if (cell.revealed)
                    {
                        color = Color(0xb8c1cc, 1.0f);
                    }
                    if (cell.flagged)
                    {
                        color = Color(0xe63946, 1.0f);
                    }
                    if (state.run.darkness && !cell.revealed)
                    {
                        color = Color(0x1b263b, 1.0f);
                    }
                    if (cell.revealed && cell.mine)
                    {
                        color = Color(0x111111, 1.0f);
                    }
                    XMMATRIX cube = XMMatrixScaling(0.92f, height, 0.92f) * XMMatrixTranslation(px, height * 0.5f, pz);
                    DrawCube(cube, color);

                    if (cell.revealed && cell.adjacent > 0 && !cell.mine)
                    {
                        XMMATRIX marker = XMMatrixScaling(0.30f, 0.10f, 0.30f) * XMMatrixTranslation(px, height + 0.10f, pz);
                        DrawCube(marker, Color(0x4cc9f0, 1.0f));
                    }
                }
            }

            if (state.boss.active)
            {
                float pulse = 1.0f + sinf(state.boss.pulse * 3.0f) * 0.12f;
                XMFLOAT4 bossColor = state.boss.phase == 1 ? Color(0xff8800, 0.95f) : (state.boss.phase == 2 ? Color(0xbb55ff, 0.95f) : Color(0xff3355, 0.95f));
                if (state.boss.phase == 1)
                {
                    XMMATRIX boss = XMMatrixScaling(pulse * 1.4f, pulse * 1.8f, pulse * 1.4f) * XMMatrixTranslation(0.0f, 1.8f, 0.0f);
                    DrawPyramid(boss, bossColor);
                }
                else if (state.boss.phase == 2)
                {
                    XMMATRIX left = XMMatrixRotationY(state.boss.pulse * 1.8f) * XMMatrixScaling(pulse * 1.1f, pulse * 1.6f, pulse * 1.1f) * XMMatrixTranslation(-0.9f, 1.7f, 0.0f);
                    XMMATRIX right = XMMatrixRotationY(-state.boss.pulse * 1.8f) * XMMatrixScaling(pulse * 1.1f, pulse * 1.6f, pulse * 1.1f) * XMMatrixTranslation(0.9f, 1.7f, 0.0f);
                    DrawPyramid(left, bossColor);
                    DrawPyramid(right, Color(0x55bbff, 0.95f));
                }
                else
                {
                    XMMATRIX core = XMMatrixScaling(pulse * 1.0f, pulse * 1.0f, pulse * 1.0f) * XMMatrixTranslation(0.0f, 1.6f, 0.0f);
                    DrawCube(core, bossColor);
                    for (int i = 0; i < 4; ++i)
                    {
                        float a = state.boss.pulse * 2.0f + XM_PIDIV2 * i;
                        XMMATRIX shard = XMMatrixRotationY(a) * XMMatrixScaling(0.45f, 1.1f, 0.45f) * XMMatrixTranslation(cosf(a) * 1.6f, 1.9f, sinf(a) * 1.6f);
                        DrawPyramid(shard, Color(0xffaa33, 0.9f));
                    }
                }

                if (state.boss.damageFlash > 0.0f)
                {
                    XMMATRIX flash = XMMatrixScaling(2.2f + state.boss.damageFlash, 0.05f, 2.2f + state.boss.damageFlash) * XMMatrixTranslation(0.0f, 0.08f, 0.0f);
                    DrawCube(flash, Color(0xffffff, state.boss.damageFlash * 0.45f));
                }

                if (state.boss.telegraphRow >= 0)
                {
                    float z = static_cast<float>(state.boss.telegraphRow) - state.rows * 0.5f + 0.5f;
                    XMMATRIX rowFx = XMMatrixScaling(static_cast<float>(state.cols) + 0.2f, 0.03f, 0.94f) * XMMatrixTranslation(0.0f, 0.05f, z);
                    DrawCube(rowFx, Color(0xff8844, 0.45f));
                }
                if (state.boss.telegraphCol >= 0)
                {
                    float x = static_cast<float>(state.boss.telegraphCol) - state.cols * 0.5f + 0.5f;
                    XMMATRIX colFx = XMMatrixScaling(0.94f, 0.03f, static_cast<float>(state.rows) + 0.2f) * XMMatrixTranslation(x, 0.05f, 0.0f);
                    DrawCube(colFx, Color(0xaa55ff, 0.45f));
                }
                if (state.boss.attackType == 3 || state.boss.castTimer > 0.0f)
                {
                    float ring = 1.8f + sinf(state.boss.pulse * 8.0f) * 0.15f;
                    XMMATRIX radial = XMMatrixScaling(ring, 0.04f, ring) * XMMatrixTranslation(0.0f, 0.04f, 0.0f);
                    DrawCube(radial, Color(0xff3355, 0.35f));
                }
            }
        }

        void DrawParticles(GameState const& state)
        {
            for (size_t i = 0; i < state.particles.size(); ++i)
            {
                float alpha = state.particles[i].life / (state.particles[i].maxLife <= 0.0f ? 1.0f : state.particles[i].maxLife);
                XMMATRIX world = XMMatrixScaling(state.particles[i].size, state.particles[i].size, state.particles[i].size)
                    * XMMatrixTranslation(state.particles[i].x, state.particles[i].y, state.particles[i].z);
                XMFLOAT4 color = Color(state.particles[i].color, alpha);
                DrawCube(world, color);
            }
        }

        void DrawBoardNumbers(GameState const& state)
        {
            if (!g_renderer.d2dRenderTarget || !g_renderer.numberFormat)
            {
                return;
            }

            D3D11_VIEWPORT vp = {};
            vp.TopLeftX = 0.0f;
            vp.TopLeftY = 0.0f;
            vp.Width = static_cast<FLOAT>(g_renderer.width);
            vp.Height = static_cast<FLOAT>(g_renderer.height);
            vp.MinDepth = 0.0f;
            vp.MaxDepth = 1.0f;

            XMMATRIX world = XMMatrixIdentity();
            for (int y = 0; y < state.rows; ++y)
            {
                for (int x = 0; x < state.cols; ++x)
                {
                    Cell const& cell = state.board[y * state.cols + x];
                    if (!cell.revealed || cell.mine || cell.adjacent <= 0)
                    {
                        continue;
                    }

                    float px = static_cast<float>(x) - state.cols * 0.5f + 0.5f;
                    float pz = static_cast<float>(y) - state.rows * 0.5f + 0.5f;
                    XMVECTOR projected = XMVector3Project(
                        XMVectorSet(px, 0.28f, pz, 1.0f),
                        vp.TopLeftX,
                        vp.TopLeftY,
                        vp.Width,
                        vp.Height,
                        vp.MinDepth,
                        vp.MaxDepth,
                        g_renderer.projection,
                        g_renderer.view,
                        world);

                    float sx = XMVectorGetX(projected);
                    float sy = XMVectorGetY(projected);
                    RectI rect =
                    {
                        static_cast<int>(sx - 28.0f),
                        static_cast<int>(sy - 28.0f),
                        static_cast<int>(sx + 28.0f),
                        static_cast<int>(sy + 28.0f)
                    };
                    DrawOutlinedTextLine(std::to_wstring(cell.adjacent), rect, AdjacentNumberColor(cell.adjacent), D2DColor(0x0f172a, 0.95f), g_renderer.numberFormat, 2);
                }
            }
        }

        void LayoutInventory(GameState& state)
        {
            int x = 28;
            int y = state.screenHeight - 126;
            for (size_t i = 0; i < state.inventory.size(); ++i)
            {
                state.inventory[i].rect.left = x;
                state.inventory[i].rect.top = y;
                state.inventory[i].rect.right = x + 94;
                state.inventory[i].rect.bottom = y + 52;
                x += 102;
                if (x + 94 > 330)
                {
                    x = 28;
                    y += 56;
                }
            }
        }

        void LayoutShop(GameState& state)
        {
            int y = state.shopRect.top + 58;
            for (size_t i = 0; i < state.shop.size(); ++i)
            {
                state.shop[i].rect.left = state.shopRect.left + 16;
                state.shop[i].rect.top = y;
                state.shop[i].rect.right = state.shopRect.right - 16;
                state.shop[i].rect.bottom = y + 64;
                y += 72;
            }
        }

        void LayoutEvent(GameState& state)
        {
            state.eventPanel.panel.left = state.screenWidth / 2 - 320;
            state.eventPanel.panel.top = state.screenHeight / 2 - 190;
            state.eventPanel.panel.right = state.screenWidth / 2 + 320;
            state.eventPanel.panel.bottom = state.screenHeight / 2 + 210;
            int y = state.eventPanel.panel.top + 124;
            for (size_t i = 0; i < state.eventPanel.options.size(); ++i)
            {
                state.eventPanel.options[i].rect.left = state.eventPanel.panel.left + 24;
                state.eventPanel.options[i].rect.top = y;
                state.eventPanel.options[i].rect.right = state.eventPanel.panel.right - 24;
                state.eventPanel.options[i].rect.bottom = y + 72;
                y += 82;
            }
        }

        void DrawHud(GameState& state)
        {
            RectI hud = { 18, 18, 250, 168 };
            DrawPanel(hud, D2DColor(0x111827, 0.9f), D2DColor(0x38bdf8));
            DrawTextLine(L"扫雷肉鸽 3D", { hud.left + 12, hud.top + 10, hud.right - 12, hud.top + 40 }, D2DColor(0xf8fafc), g_renderer.titleFormat);
            DrawTextLine(L"层数: " + std::to_wstring(state.level), { hud.left + 12, hud.top + 52, hud.right - 12, hud.top + 72 }, D2DColor(0xe5e7eb), g_renderer.textFormat);
            DrawTextLine(L"生命: " + std::to_wstring(state.lives), { hud.left + 12, hud.top + 76, hud.right - 12, hud.top + 96 }, D2DColor(0xfca5a5), g_renderer.textFormat);
            DrawTextLine(L"金币: " + std::to_wstring(state.gold), { hud.left + 12, hud.top + 100, hud.right - 12, hud.top + 120 }, D2DColor(0xfde68a), g_renderer.textFormat);
            DrawTextLine(L"灵质: " + std::to_wstring(state.upgrades.essence), { hud.left + 12, hud.top + 124, hud.right - 12, hud.top + 144 }, D2DColor(0xc4b5fd), g_renderer.textFormat);
            DrawTextLine(L"槽位: " + std::to_wstring(state.currentSaveSlot + 1), { hud.left + 120, hud.top + 124, hud.right - 12, hud.top + 144 }, D2DColor(0x93c5fd), g_renderer.smallFormat);

            RectI status = { 18, 178, 250, 312 };
            DrawPanel(status, D2DColor(0x1e293b, 0.9f), D2DColor(0x34d399));
            DrawTextLine(L"右键拖拽旋转  Q/E 旋转  滚轮缩放  M 存档", { status.left + 12, status.top + 10, status.right - 12, status.top + 30 }, D2DColor(0xe2e8f0), g_renderer.smallFormat);
            DrawTextLine(L"护盾: " + std::to_wstring(state.run.shields), { status.left + 12, status.top + 40, status.right - 12, status.top + 60 }, D2DColor(0xa7f3d0), g_renderer.smallFormat);
            DrawTextLine(L"雷感: " + std::to_wstring(state.upgrades.scanner + state.run.scannerBonus), { status.left + 12, status.top + 62, status.right - 12, status.top + 82 }, D2DColor(0xbfdbfe), g_renderer.smallFormat);
            DrawTextLine(L"幸运: " + std::to_wstring(state.upgrades.luck + state.run.luckBonus), { status.left + 12, status.top + 84, status.right - 12, status.top + 104 }, D2DColor(0xfde68a), g_renderer.smallFormat);
            DrawTextLine(state.run.darkness ? L"诅咒: 黑暗" : L"诅咒: 无", { status.left + 12, status.top + 106, status.right - 12, status.top + 126 }, state.run.darkness ? D2DColor(0xf87171) : D2DColor(0x86efac), g_renderer.smallFormat);

            if (state.boss.active)
            {
                RectI boss = { state.screenWidth / 2 - 180, 18, state.screenWidth / 2 + 180, 74 };
                DrawPanel(boss, D2DColor(0x1f2937, 0.92f), D2DColor(0xfb923c));
                DrawTextLine(state.boss.name + L"  HP " + std::to_wstring(state.boss.hp) + L" / " + std::to_wstring(state.boss.maxHp), { boss.left + 12, boss.top + 8, boss.right - 12, boss.top + 28 }, D2DColor(0xf8fafc), g_renderer.textFormat);
                RectI bar = { boss.left + 16, boss.top + 38, boss.right - 16, boss.top + 52 };
                DrawPanel(bar, D2DColor(0x111827, 0.95f), D2DColor(0x374151));
                float ratio = state.boss.maxHp > 0 ? static_cast<float>(state.boss.hp) / static_cast<float>(state.boss.maxHp) : 0.0f;
                if (ratio < 0.0f) ratio = 0.0f;
                RectI fill = { bar.left + 2, bar.top + 2, bar.left + 2 + static_cast<int>((bar.right - bar.left - 4) * ratio), bar.bottom - 2 };
                DrawPanel(fill, D2DColor(0xf97316, 0.95f), D2DColor(0xfbbf24));
            }
        }

        void DrawInventory(GameState& state)
        {
            LayoutInventory(state);
            RectI panel = { 18, state.screenHeight - 140, 336, state.screenHeight - 18 };
            DrawPanel(panel, D2DColor(0x1f2937, 0.92f), D2DColor(0x60a5fa));
            DrawTextLine(L"背包", { panel.left + 12, panel.top + 8, panel.right - 12, panel.top + 28 }, D2DColor(0xf8fafc), g_renderer.textFormat);
            for (size_t i = 0; i < state.inventory.size() && i < 6; ++i)
            {
                DrawPanel(state.inventory[i].rect, D2DColor(0x111827, 0.96f), RarityColor(state.inventory[i].def.rarity));
                DrawTextLine(L"[" + std::to_wstring(static_cast<int>(i) + 1) + L"] " + std::wstring(state.inventory[i].def.name),
                    { state.inventory[i].rect.left + 6, state.inventory[i].rect.top + 4, state.inventory[i].rect.right - 6, state.inventory[i].rect.top + 22 },
                    D2DColor(0xe5e7eb), g_renderer.smallFormat);
                DrawTextLine(L"x" + std::to_wstring(state.inventory[i].charges),
                    { state.inventory[i].rect.left + 6, state.inventory[i].rect.top + 24, state.inventory[i].rect.right - 6, state.inventory[i].rect.bottom - 6 },
                    RarityColor(state.inventory[i].def.rarity), g_renderer.smallFormat);
            }
        }

        void DrawShop(GameState& state)
        {
            if (!state.shopOpen)
            {
                return;
            }
            LayoutShop(state);
            DrawPanel(state.shopRect, D2DColor(0x1e293b, 0.95f), D2DColor(0xfbbf24));
            DrawTextLine(L"商店", { state.shopRect.left + 14, state.shopRect.top + 8, state.shopRect.right - 14, state.shopRect.top + 36 }, D2DColor(0xf8fafc), g_renderer.titleFormat);
            for (size_t i = 0; i < state.shop.size(); ++i)
            {
                DrawPanel(state.shop[i].rect, D2DColor(0x0f172a, 0.95f), RarityColor(state.shop[i].def.rarity));
                DrawTextLine(std::wstring(state.shop[i].def.name), { state.shop[i].rect.left + 8, state.shop[i].rect.top + 4, state.shop[i].rect.right - 8, state.shop[i].rect.top + 22 }, D2DColor(0xf8fafc), g_renderer.smallFormat);
                DrawTextLine(state.shop[i].def.description, { state.shop[i].rect.left + 8, state.shop[i].rect.top + 22, state.shop[i].rect.right - 8, state.shop[i].rect.top + 40 }, D2DColor(0xcbd5e1), g_renderer.smallFormat);
                DrawTextLine(L"价格: " + std::to_wstring(state.shop[i].price), { state.shop[i].rect.left + 8, state.shop[i].rect.top + 42, state.shop[i].rect.right - 8, state.shop[i].rect.bottom - 6 }, RarityColor(state.shop[i].def.rarity), g_renderer.smallFormat);
            }
            DrawPanel(state.shopRefreshRect, D2DColor(0x1f2937, 0.98f), D2DColor(0x60a5fa));
            DrawTextLine(L"刷新商品 - " + std::to_wstring(20 + state.level * 3) + L" 金币", state.shopRefreshRect, D2DColor(0xe5e7eb), g_renderer.centerFormat);
        }

        void DrawEvent(GameState& state)
        {
            if (!state.eventPanel.open)
            {
                return;
            }
            LayoutEvent(state);
            DrawPanel(state.eventPanel.panel, D2DColor(0x111827, 0.96f), D2DColor(0xc084fc));
            DrawTextLine(state.eventPanel.title, { state.eventPanel.panel.left + 18, state.eventPanel.panel.top + 12, state.eventPanel.panel.right - 18, state.eventPanel.panel.top + 44 }, D2DColor(0xf8fafc), g_renderer.titleFormat);
            DrawTextLine(state.eventPanel.body, { state.eventPanel.panel.left + 18, state.eventPanel.panel.top + 54, state.eventPanel.panel.right - 18, state.eventPanel.panel.top + 92 }, D2DColor(0xd1d5db), g_renderer.textFormat);
            for (size_t i = 0; i < state.eventPanel.options.size(); ++i)
            {
                DrawPanel(state.eventPanel.options[i].rect, D2DColor(0x1f2937, 0.98f), D2DColor(0xa855f7));
                DrawTextLine(state.eventPanel.options[i].title, { state.eventPanel.options[i].rect.left + 10, state.eventPanel.options[i].rect.top + 8, state.eventPanel.options[i].rect.right - 10, state.eventPanel.options[i].rect.top + 28 }, D2DColor(0xf8fafc), g_renderer.textFormat);
                DrawTextLine(state.eventPanel.options[i].description, { state.eventPanel.options[i].rect.left + 10, state.eventPanel.options[i].rect.top + 34, state.eventPanel.options[i].rect.right - 10, state.eventPanel.options[i].rect.bottom - 8 }, D2DColor(0xcbd5e1), g_renderer.smallFormat);
            }
        }

        void DrawMeta(GameState& state)
        {
            if (!state.meta.open)
            {
                return;
            }

            auto intersects = [](RectI const& a, RectI const& b) -> bool
            {
                return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
            };

            auto clipRect = [](RectI const& rect, RectI const& bounds) -> RectI
            {
                RectI clipped = rect;
                if (clipped.left < bounds.left) clipped.left = bounds.left;
                if (clipped.top < bounds.top) clipped.top = bounds.top;
                if (clipped.right > bounds.right) clipped.right = bounds.right;
                if (clipped.bottom > bounds.bottom) clipped.bottom = bounds.bottom;
                return clipped;
            };

            RectI upgradeTab = { state.meta.upgradesPanel.left + 14, state.meta.upgradesPanel.top - 28, state.meta.upgradesPanel.left + 162, state.meta.upgradesPanel.top + 10 };
            RectI saveTab = { state.meta.savesPanel.left + 14, state.meta.savesPanel.top - 28, state.meta.savesPanel.left + 162, state.meta.savesPanel.top + 10 };

            DrawPanel(state.meta.panel, D2DColor(0x111827, 0.97f), D2DColor(0x22c55e));
            DrawTextLine(L"成长 / 存档", { state.meta.panel.left + 18, state.meta.panel.top + 14, state.meta.panel.right - 18, state.meta.panel.top + 44 }, D2DColor(0xf8fafc), g_renderer.titleFormat);
            DrawTextLine(L"灵质: " + std::to_wstring(state.upgrades.essence) + L"    历史最深层: " + std::to_wstring(state.upgrades.highLevel) + L"    当前槽位: " + std::to_wstring(state.currentSaveSlot + 1), { state.meta.panel.left + 18, state.meta.panel.top + 48, state.meta.panel.right - 18, state.meta.panel.top + 68 }, D2DColor(0xd1d5db), g_renderer.textFormat);

            DrawPanel(upgradeTab, D2DColor(0x064e3b, 0.98f), D2DColor(0x4ade80));
            DrawTextLine(L"成长页签", upgradeTab, D2DColor(0xf0fdf4), g_renderer.centerFormat);
            DrawPanel(state.meta.upgradesPanel, D2DColor(0x0f172a, 0.98f), D2DColor(0x34d399, 0.95f));
            DrawTextLine(L"成长强化", { state.meta.upgradesPanel.left + 12, state.meta.upgradesPanel.top + 10, state.meta.upgradesPanel.right - 12, state.meta.upgradesPanel.top + 34 }, D2DColor(0xf8fafc), g_renderer.textFormat);
            DrawTextLine(L"局外成长 / 滚轮滚动列表", { state.meta.upgradesPanel.left + 12, state.meta.upgradesPanel.top + 30, state.meta.upgradesPanel.right - 12, state.meta.upgradesPanel.top + 48 }, D2DColor(0x94a3b8), g_renderer.smallFormat);

            for (size_t i = 0; i < state.meta.buttons.size(); ++i)
            {
                MetaButton const& button = state.meta.buttons[i];
                if (button.section != 0 || !intersects(button.rect, state.meta.upgradesViewport))
                {
                    continue;
                }

                RectI clipped = clipRect(button.rect, state.meta.upgradesViewport);
                DrawPanel(clipped, D2DColor(0x1f2937, 0.99f), D2DColor(0x34d399));
                std::wstring title = button.title + L"    代价: " + std::to_wstring(button.cost);
                DrawTextLine(title, { clipped.left + 10, clipped.top + 8, clipped.right - 10, clipped.top + 26 }, D2DColor(0xf8fafc), g_renderer.textFormat);
                DrawTextLine(button.description, { clipped.left + 10, clipped.top + 26, clipped.right - 10, clipped.bottom - 8 }, D2DColor(0xcbd5e1), g_renderer.smallFormat);
            }

            DrawPanel(state.meta.upgradeScrollTrack, D2DColor(0x0b1220, 0.95f), D2DColor(0x334155));
            DrawPanel(state.meta.upgradeScrollThumb, D2DColor(0x22c55e, state.meta.upgradeScrollMax > 0 ? 0.9f : 0.35f), D2DColor(0x86efac));

            DrawPanel(saveTab, D2DColor(0x1d4ed8, 0.98f), D2DColor(0x93c5fd));
            DrawTextLine(L"存档页签", saveTab, D2DColor(0xeff6ff), g_renderer.centerFormat);
            DrawPanel(state.meta.savesPanel, D2DColor(0x0f172a, 0.98f), D2DColor(0x60a5fa, 0.95f));
            DrawTextLine(L"存档管理", { state.meta.savesPanel.left + 12, state.meta.savesPanel.top + 10, state.meta.savesPanel.right - 12, state.meta.savesPanel.top + 34 }, D2DColor(0xf8fafc), g_renderer.textFormat);
            DrawTextLine(L"读取 / 覆盖 / 保存当前成长", { state.meta.savesPanel.left + 12, state.meta.savesPanel.top + 30, state.meta.savesPanel.right - 12, state.meta.savesPanel.top + 48 }, D2DColor(0x94a3b8), g_renderer.smallFormat);

            for (int slot = 0; slot < 3; ++slot)
            {
                RectI const& card = state.meta.saveSlotCards[slot];
                bool used = state.saveSlots.size() > static_cast<size_t>(slot) && state.saveSlots[slot].used;
                bool current = state.currentSaveSlot == slot;
                DrawPanel(card, D2DColor(current ? 0x1e3a5f : 0x1f2937, 0.99f), D2DColor(current ? 0x93c5fd : 0x475569));

                std::wstring title = L"槽位 " + std::to_wstring(slot + 1);
                if (current)
                {
                    title += L"  [当前]";
                }
                DrawTextLine(title, { card.left + 10, card.top + 8, card.right - 10, card.top + 28 }, D2DColor(0xf8fafc), g_renderer.textFormat);

                std::wstring info = used
                    ? (L"灵质 " + std::to_wstring(state.saveSlots[slot].essence) + L"    历史层数 " + std::to_wstring(state.saveSlots[slot].highLevel))
                    : L"空存档，可直接写入";
                DrawTextLine(info, { card.left + 10, card.top + 34, card.right - 10, card.top + 54 }, D2DColor(0xcbd5e1), g_renderer.smallFormat);

                if (used)
                {
                    std::wstring stats = L"生命+" + std::to_wstring(state.saveSlots[slot].extraLives)
                        + L"  金币+" + std::to_wstring(state.saveSlots[slot].startingGold)
                        + L"  雷感+" + std::to_wstring(state.saveSlots[slot].scanner)
                        + L"  折扣+" + std::to_wstring(state.saveSlots[slot].merchantDiscount)
                        + L"  幸运+" + std::to_wstring(state.saveSlots[slot].luck);
                    DrawTextLine(stats, { card.left + 10, card.top + 54, card.right - 10, card.top + 70 }, D2DColor(0x93c5fd), g_renderer.smallFormat);
                }
            }

            for (size_t i = 0; i < state.meta.buttons.size(); ++i)
            {
                MetaButton const& button = state.meta.buttons[i];
                if (button.section == 1)
                {
                    bool isLoad = button.id >= Event_MetaLoadSlot1 && button.id <= Event_MetaLoadSlot3;
                    DrawPanel(button.rect, D2DColor(isLoad ? 0x1d4ed8 : 0x166534, 0.98f), D2DColor(isLoad ? 0x93c5fd : 0x86efac));
                    DrawTextLine(button.title, { button.rect.left + 8, button.rect.top + 5, button.rect.right - 8, button.rect.bottom - 5 }, D2DColor(0xf8fafc), g_renderer.centerFormat);
                }
                else if (button.section == 2)
                {
                    DrawPanel(button.rect, D2DColor(0x14532d, 0.98f), D2DColor(0x4ade80));
                    DrawTextLine(button.title, { button.rect.left + 10, button.rect.top + 8, button.rect.right - 10, button.rect.top + 28 }, D2DColor(0xf8fafc), g_renderer.textFormat);
                    DrawTextLine(button.description, { button.rect.left + 10, button.rect.top + 22, button.rect.right - 10, button.rect.bottom - 6 }, D2DColor(0xdcfce7), g_renderer.smallFormat);
                }
            }
        }

        void DrawLog(GameState const& state)
        {
            RectI panel = { g_renderer.width - 320, g_renderer.height - 160, g_renderer.width - 20, g_renderer.height - 8 };
            DrawPanel(panel, D2DColor(0x111827, 0.92f), D2DColor(0xf59e0b));
            DrawTextLine(L"冒险记录", { panel.left + 12, panel.top + 8, panel.right - 12, panel.top + 28 }, D2DColor(0xf8fafc), g_renderer.textFormat);
            int y = panel.top + 34;
            for (size_t i = 0; i < state.log.size(); ++i)
            {
                DrawTextLine(state.log[i], { panel.left + 12, y, panel.right - 12, y + 18 }, D2DColor(0xd1d5db), g_renderer.smallFormat);
                y += 18;
            }
        }

        void DrawTransition(GameState const& state)
        {
            if (!state.transition.active)
            {
                return;
            }
            float alpha = state.transition.timer / (state.transition.duration <= 0.0f ? 1.0f : state.transition.duration);
            if (alpha < 0.0f) alpha = 0.0f;
            if (alpha > 1.0f) alpha = 1.0f;
            RectI panel = { g_renderer.width / 2 - 220, 18, g_renderer.width / 2 + 220, 88 };
            DrawPanel(panel, D2DColor(0x0f172a, 0.42f * alpha + 0.08f), D2DColor(0x60a5fa, 0.75f * alpha));
            DrawTextLine(state.transition.title, { panel.left + 10, panel.top + 8, panel.right - 10, panel.top + 38 }, D2DColor(0xf8fafc, alpha), g_renderer.textFormat);
            DrawTextLine(state.transition.subtitle, { panel.left + 10, panel.top + 34, panel.right - 10, panel.bottom - 8 }, D2DColor(0xdbeafe, alpha), g_renderer.centerFormat);
        }

        void DrawPostOverlay(GameState const& state)
        {
            RectI full = { 0, 0, g_renderer.width, g_renderer.height };
            float pulse = (sinf(state.vignettePulse * 2.0f) + 1.0f) * 0.5f;
            float darkAlpha = state.run.darkness ? (0.12f + pulse * 0.08f + state.postFxStrength * 0.08f) : state.postFxStrength * 0.04f;
            DrawPanel(full, D2DColor(0x000814, darkAlpha), D2DColor(0x0f172a, 0.02f));

            if (state.hitFlash > 0.0f)
            {
                DrawPanel(full, D2DColor(0xff4d6d, state.hitFlash * 0.25f), D2DColor(0xffffff, 0.0f));
            }

            RectI top = { 0, 0, g_renderer.width, 40 };
            RectI bottom = { 0, g_renderer.height - 40, g_renderer.width, g_renderer.height };
            RectI left = { 0, 0, 40, g_renderer.height };
            RectI right = { g_renderer.width - 40, 0, g_renderer.width, g_renderer.height };
            DrawPanel(top, D2DColor(0x000000, 0.08f + darkAlpha), D2DColor(0x000000, 0.0f));
            DrawPanel(bottom, D2DColor(0x000000, 0.08f + darkAlpha), D2DColor(0x000000, 0.0f));
            DrawPanel(left, D2DColor(0x000000, 0.08f + darkAlpha), D2DColor(0x000000, 0.0f));
            DrawPanel(right, D2DColor(0x000000, 0.08f + darkAlpha), D2DColor(0x000000, 0.0f));
        }
    }

    bool InitializeRenderer(HWND hwnd, int width, int height)
    {
        ShutdownRenderer();
        g_renderer.hwnd = hwnd;
        g_renderer.width = width;
        g_renderer.height = height;
        g_renderer.initialized = false;
        g_renderer.lastError = S_OK;

        HRESULT hr = CreateDeviceResources();
        if (FAILED(hr))
        {
            ShutdownRenderer();
            return false;
        }

        return true;
    }

    void ShutdownRenderer()
    {
        ReleaseBackBufferResources();
        SafeRelease(&g_renderer.rasterizerState);
        SafeRelease(&g_renderer.alphaBlend);
        SafeRelease(&g_renderer.postConstantBuffer);
        SafeRelease(&g_renderer.postIndexBuffer);
        SafeRelease(&g_renderer.postVertexBuffer);
        SafeRelease(&g_renderer.postInputLayout);
        SafeRelease(&g_renderer.postPixelShader);
        SafeRelease(&g_renderer.postVertexShader);
        SafeRelease(&g_renderer.constantBuffer);
        SafeRelease(&g_renderer.pyramidIndexBuffer);
        SafeRelease(&g_renderer.pyramidVertexBuffer);
        SafeRelease(&g_renderer.indexBuffer);
        SafeRelease(&g_renderer.vertexBuffer);
        SafeRelease(&g_renderer.samplerState);
        SafeRelease(&g_renderer.detailTexture);
        SafeRelease(&g_renderer.normalTexture);
        SafeRelease(&g_renderer.tileTexture);
        SafeRelease(&g_renderer.inputLayout);
        SafeRelease(&g_renderer.pixelShader);
        SafeRelease(&g_renderer.vertexShader);
        SafeRelease(&g_renderer.swapChain);
        SafeRelease(&g_renderer.context);
        SafeRelease(&g_renderer.device);
        SafeRelease(&g_renderer.centerFormat);
        SafeRelease(&g_renderer.numberFormat);
        SafeRelease(&g_renderer.titleFormat);
        SafeRelease(&g_renderer.smallFormat);
        SafeRelease(&g_renderer.textFormat);
        SafeRelease(&g_renderer.dwriteFactory);
        SafeRelease(&g_renderer.d2dFactory);
        g_renderer.initialized = false;
    }

    void ResizeRenderer(int width, int height)
    {
        if (!g_renderer.device || !g_renderer.context || !g_renderer.swapChain || width <= 0 || height <= 0)
        {
            return;
        }
        g_renderer.width = width;
        g_renderer.height = height;
        ReleaseBackBufferResources();
        g_renderer.context->OMSetRenderTargets(0, nullptr, nullptr);
        HRESULT hr = g_renderer.swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr))
        {
            TraceRendererFailure("ResizeBuffers", hr);
            return;
        }

        hr = CreateSceneRenderTarget();
        if (FAILED(hr))
        {
            TraceRendererFailure("CreateSceneRenderTarget(resize)", hr);
            return;
        }

        hr = CreateBackBufferResources();
        if (FAILED(hr))
        {
            TraceRendererFailure("CreateBackBufferResources(resize)", hr);
            return;
        }

        g_renderer.lastError = S_OK;
        g_renderer.initialized = true;
    }

    bool ScreenToGroundPoint(GameState const& state, POINT pt, float& worldX, float& worldZ)
    {
        UpdateCamera(state);

        D3D11_VIEWPORT vp = {};
        vp.TopLeftX = 0;
        vp.TopLeftY = 0;
        vp.Width = static_cast<FLOAT>(g_renderer.width);
        vp.Height = static_cast<FLOAT>(g_renderer.height);
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;

        XMMATRIX world = XMMatrixIdentity();
        XMVECTOR nearPoint = XMVector3Unproject(XMVectorSet(static_cast<float>(pt.x), static_cast<float>(pt.y), 0.0f, 1.0f), vp.TopLeftX, vp.TopLeftY, vp.Width, vp.Height, vp.MinDepth, vp.MaxDepth, g_renderer.projection, g_renderer.view, world);
        XMVECTOR farPoint = XMVector3Unproject(XMVectorSet(static_cast<float>(pt.x), static_cast<float>(pt.y), 1.0f, 1.0f), vp.TopLeftX, vp.TopLeftY, vp.Width, vp.Height, vp.MinDepth, vp.MaxDepth, g_renderer.projection, g_renderer.view, world);
        XMVECTOR dir = XMVector3Normalize(farPoint - nearPoint);

        float ny = XMVectorGetY(nearPoint);
        float dy = XMVectorGetY(dir);
        if (fabs(dy) < 0.0001f)
        {
            return false;
        }

        float t = -ny / dy;
        if (t < 0.0f)
        {
            return false;
        }

        XMVECTOR hit = nearPoint + dir * t;
        worldX = XMVectorGetX(hit);
        worldZ = XMVectorGetZ(hit);
        return true;
    }

    bool ScreenToBoardTile(GameState const& state, POINT pt, int& tileX, int& tileY)
    {
        float hx = 0.0f;
        float hz = 0.0f;
        if (!ScreenToGroundPoint(state, pt, hx, hz))
        {
            return false;
        }
        hx += state.cols * 0.5f;
        hz += state.rows * 0.5f;
        int x = static_cast<int>(floor(hx));
        int y = static_cast<int>(floor(hz));
        if (x < 0 || y < 0 || x >= state.cols || y >= state.rows)
        {
            return false;
        }
        tileX = x;
        tileY = y;
        return true;
    }

    void RenderFrame(GameState& state)
    {
        if (!HasCoreRenderResources())
        {
            return;
        }

        UpdateCamera(state);

        FLOAT clearColor[4] = { 0.04f, 0.07f, 0.13f, 1.0f };
        g_renderer.context->OMSetRenderTargets(1, &g_renderer.sceneRenderTargetView, g_renderer.depthStencilView);
        g_renderer.context->ClearRenderTargetView(g_renderer.sceneRenderTargetView, clearColor);
        g_renderer.context->ClearDepthStencilView(g_renderer.depthStencilView, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

        D3D11_VIEWPORT vp = {};
        vp.Width = static_cast<FLOAT>(g_renderer.width);
        vp.Height = static_cast<FLOAT>(g_renderer.height);
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        g_renderer.context->RSSetViewports(1, &vp);

        FLOAT blendFactor[4] = { 0,0,0,0 };
        g_renderer.context->OMSetBlendState(g_renderer.alphaBlend, blendFactor, 0xffffffffu);
        SetupPipeline();

        XMMATRIX ground = XMMatrixScaling(static_cast<float>(state.cols) + 2.0f, 0.02f, static_cast<float>(state.rows) + 2.0f) * XMMatrixTranslation(0.0f, -0.02f, 0.0f);
        DrawCube(ground, Color(0x243b53, 1.0f));
        DrawBoard(state);
        DrawParticles(state);
        DrawPostProcess(state);

        if (g_renderer.d2dRenderTarget)
        {
            g_renderer.d2dRenderTarget->BeginDraw();
            DrawBoardNumbers(state);
            DrawHud(state);
            DrawInventory(state);
            DrawShop(state);
            DrawEvent(state);
            DrawMeta(state);
            DrawLog(state);
            DrawTransition(state);
            DrawPostOverlay(state);
            g_renderer.d2dRenderTarget->EndDraw();
        }

        g_renderer.swapChain->Present(1, 0);
    }
}
