#ifdef _WIN32

// Hands the finished pictures to the headset through Direct3D 11. The game still draws them with OpenGL.
// SteamVR shows some pictures of an OpenGL app one frame late, which makes any movement jitter.

#include "vr/windows/d3d_bridge.h"

#include "game/sdl.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <cstring>

namespace vr::platform {
    namespace {
        using Microsoft::WRL::ComPtr;

        constexpr GLenum AccessWriteDiscard = 0x0002; // WGL_ACCESS_WRITE_DISCARD_NV

        struct Interop {
            HANDLE(WINAPI* open)(void* device) = nullptr;
            BOOL(WINAPI* close)(HANDLE device) = nullptr;
            HANDLE(WINAPI* add)(HANDLE device, void* resource, GLuint name, GLenum type, GLenum access) = nullptr;
            BOOL(WINAPI* remove)(HANDLE device, HANDLE object) = nullptr;
            BOOL(WINAPI* lock)(HANDLE device, GLint count, HANDLE* objects) = nullptr;
            BOOL(WINAPI* unlock)(HANDLE device, GLint count, HANDLE* objects) = nullptr;
        };

        Interop interop;
        HANDLE shared = nullptr;
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        ComPtr<ID3D11VertexShader> cover;
        ComPtr<ID3D11PixelShader> turnOver;

        template <typename T>
        bool find(T& function, const char* name)
        {
            function = reinterpret_cast<T>(reinterpret_cast<void*>(wglGetProcAddress(name)));
            return function != nullptr;
        }

        bool worked(HRESULT result, const char* what)
        {
            if (SUCCEEDED(result)) {
                return true;
            }
            SDL_Log("DeusExXR_VR: Direct3D: %s failed (0x%lx)", what, static_cast<unsigned long>(result));
            return false;
        }

        // OpenGL's first row is at the bottom, Direct3D's at the top.
        constexpr char shaders[] = R"(
Texture2D picture : register(t0);
float4 cover(uint corner : SV_VertexID) : SV_Position
{
    return float4(corner == 2 ? 3 : -1, corner == 1 ? 3 : -1, 0, 1);
}
float4 turnOver(float4 place : SV_Position) : SV_Target
{
    uint width, height;
    picture.GetDimensions(width, height);
    return picture.Load(int3(place.x, height - 1 - uint(place.y), 0));
}
)";

        bool compile(const char* entry, const char* model, ComPtr<ID3DBlob>& code)
        {
            ComPtr<ID3DBlob> errors;
            return worked(D3DCompile(shaders, sizeof(shaders) - 1, nullptr, nullptr, nullptr, entry, model, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors), entry);
        }

        bool start(const LUID& wanted)
        {
            if (!find(interop.open, "wglDXOpenDeviceNV") || !find(interop.close, "wglDXCloseDeviceNV") || !find(interop.add, "wglDXRegisterObjectNV")
                || !find(interop.remove, "wglDXUnregisterObjectNV") || !find(interop.lock, "wglDXLockObjectsNV") || !find(interop.unlock, "wglDXUnlockObjectsNV")) {
                SDL_Log("DeusExXR_VR: the graphics driver cannot share OpenGL pictures with Direct3D");
                return false;
            }
            ComPtr<IDXGIFactory1> factory;
            if (!worked(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "listing the graphics cards")) {
                return false;
            }
            ComPtr<IDXGIAdapter1> adapter;
            for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; i++) {
                DXGI_ADAPTER_DESC1 about;
                if (SUCCEEDED(adapter->GetDesc1(&about)) && std::memcmp(&about.AdapterLuid, &wanted, sizeof(LUID)) == 0) {
                    break;
                }
                adapter.Reset();
            }
            // SteamVR's virtual headset does not name a card.
            const D3D_DRIVER_TYPE type = adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
            ComPtr<ID3DBlob> coverCode;
            ComPtr<ID3DBlob> turnOverCode;
            if (!worked(D3D11CreateDevice(adapter.Get(), type, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "starting")
                || !compile("cover", "vs_4_0", coverCode) || !compile("turnOver", "ps_4_0", turnOverCode)
                || !worked(device->CreateVertexShader(coverCode->GetBufferPointer(), coverCode->GetBufferSize(), nullptr, &cover), "making a shader")
                || !worked(device->CreatePixelShader(turnOverCode->GetBufferPointer(), turnOverCode->GetBufferSize(), nullptr, &turnOver), "making a shader")) {
                return false;
            }
            shared = interop.open(device.Get());
            if (!shared) {
                SDL_Log("DeusExXR_VR: OpenGL and the headset use different graphics cards");
            }
            return shared != nullptr;
        }

        class D3dBridge : public Bridge {
        public:
            D3dBridge() = default;

            ~D3dBridge() override
            {
                if (object) {
                    if (locked) {
                        interop.unlock(shared, 1, &object);
                    }
                    interop.remove(shared, object);
                }
                glDeleteTextures(1, &texture);
            }

            bool create(XrSwapchain swapchain, GLsizei width, GLsizei height)
            {
                uint32_t count = 0;
                if (!check(xrEnumerateSwapchainImages(swapchain, 0, &count, nullptr), "listing images")) {
                    return false;
                }
                std::vector<XrSwapchainImageD3D11KHR> images(count, make<XrSwapchainImageD3D11KHR>(XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR));
                if (!check(xrEnumerateSwapchainImages(swapchain, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())), "listing images")) {
                    return false;
                }
                // The colours are display-ready, so they are stored as they are.
                D3D11_RENDER_TARGET_VIEW_DESC view {};
                view.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                for (const XrSwapchainImageD3D11KHR& image : images) {
                    targets.emplace_back();
                    if (!worked(device->CreateRenderTargetView(image.texture, &view, &targets.back()), "opening a headset picture")) {
                        return false;
                    }
                }
                D3D11_TEXTURE2D_DESC desc {};
                desc.Width = static_cast<UINT>(width);
                desc.Height = static_cast<UINT>(height);
                desc.MipLevels = 1;
                desc.ArraySize = 1;
                desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
                if (!worked(device->CreateTexture2D(&desc, nullptr, &picture), "making a picture")
                    || !worked(device->CreateShaderResourceView(picture.Get(), nullptr, &source), "reading a picture")) {
                    return false;
                }
                glGenTextures(1, &texture);
                object = interop.add(shared, picture.Get(), texture, GL_TEXTURE_2D, AccessWriteDiscard);
                if (!object) {
                    SDL_Log("DeusExXR_VR: sharing a picture with Direct3D failed (0x%lx)", static_cast<unsigned long>(GetLastError()));
                    return false;
                }
                area = { 0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1 };
                return take();
            }

            size_t count() const override { return targets.size(); }

            bool take() override
            {
                if (!locked) {
                    locked = interop.lock(shared, 1, &object);
                }
                return locked;
            }

            void give(uint32_t image) override
            {
                if (!locked) {
                    return;
                }
                // Unlocking also makes Direct3D wait until OpenGL has finished the picture.
                interop.unlock(shared, 1, &object);
                locked = false;
                ID3D11RenderTargetView* target = targets[image].Get();
                context->OMSetRenderTargets(1, &target, nullptr);
                context->RSSetViewports(1, &area);
                context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                context->VSSetShader(cover.Get(), nullptr, 0);
                context->PSSetShader(turnOver.Get(), nullptr, 0);
                context->PSSetShaderResources(0, 1, source.GetAddressOf());
                context->Draw(3, 0);
                ID3D11ShaderResourceView* none = nullptr;
                context->PSSetShaderResources(0, 1, &none);
                context->OMSetRenderTargets(0, nullptr, nullptr);
                context->Flush();
            }

        private:
            std::vector<ComPtr<ID3D11RenderTargetView>> targets;
            ComPtr<ID3D11Texture2D> picture;
            ComPtr<ID3D11ShaderResourceView> source;
            D3D11_VIEWPORT area {};
            HANDLE object = nullptr;
            bool locked = false;
        };
    }

    const void* d3dBinding(XrInstance instance, XrSystemId system)
    {
        PFN_xrGetD3D11GraphicsRequirementsKHR getRequirements = nullptr;
        if (XR_FAILED(xrGetInstanceProcAddr(instance, "xrGetD3D11GraphicsRequirementsKHR", reinterpret_cast<PFN_xrVoidFunction*>(&getRequirements)))) {
            return nullptr;
        }
        auto requirements = make<XrGraphicsRequirementsD3D11KHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR);
        if (!check(getRequirements(instance, system, &requirements), "reading the graphics requirements") || !start(requirements.adapterLuid)) {
            stopD3d();
            return nullptr;
        }
        static auto binding = make<XrGraphicsBindingD3D11KHR>(XR_TYPE_GRAPHICS_BINDING_D3D11_KHR);
        binding.device = device.Get();
        return &binding;
    }

    int64_t d3dFormat()
    {
        return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    }

    std::unique_ptr<Bridge> d3dBridge(XrSwapchain swapchain, GLsizei width, GLsizei height)
    {
        auto result = std::make_unique<D3dBridge>();
        if (!result->create(swapchain, width, height)) {
            return nullptr;
        }
        return result;
    }

    void stopD3d()
    {
        if (shared) {
            interop.close(shared);
        }
        shared = nullptr;
        cover.Reset();
        turnOver.Reset();
        context.Reset();
        device.Reset();
    }
}

#endif
