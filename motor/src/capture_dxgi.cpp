// Desktop Duplication de Windows 8+. Todas las llamadas posteriores a Vista
// pasan por el módulo del sistema y las interfaces COM obtenidas en ejecución.
#include <windows.h>
#pragma warning(push, 3)
#include <d3d11.h>
#include <dxgi1_2.h>
#pragma warning(pop)
#include <new>
#include <cstring>

template<class T> struct Com {
    T* p = nullptr;
    ~Com() { if (p) p->Release(); }
    T* operator->() const { return p; }
    void** address() { return reinterpret_cast<void**>(&p); }
};

struct Duplication {
    Com<ID3D11Device> device;
    Com<ID3D11DeviceContext> context;
    Com<IDXGIOutputDuplication> output;
    Com<ID3D11Texture2D> staging;
    unsigned width = 0, height = 0;
    bool ready = false, pointer = false;

    bool init(unsigned w, unsigned h) {
        wchar_t path[MAX_PATH]{};
        const UINT n = GetSystemDirectoryW(path, MAX_PATH);
        if (!n || n >= MAX_PATH - 12 || wcscat_s(path, L"\\d3d11.dll")) return false;
        // Se mantiene el módulo mientras vive el proceso (una sola referencia).
        static const HMODULE lib = LoadLibraryW(path);
        if (!lib) return false;
        const FARPROC address = GetProcAddress(lib, "D3D11CreateDevice");
        decltype(&D3D11CreateDevice) create = nullptr;
        std::memcpy(&create, &address, sizeof create);
        if (!create || FAILED(create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                     D3D11_SDK_VERSION, &device.p, nullptr, &context.p))) return false;
        Com<IDXGIDevice> dx;
        Com<IDXGIAdapter> adapter;
        if (FAILED(device->QueryInterface(__uuidof(IDXGIDevice), dx.address())) ||
            FAILED(dx->GetAdapter(&adapter.p))) return false;
        for (UINT i = 0; ; ++i) {
            Com<IDXGIOutput> candidate;
            DXGI_OUTPUT_DESC desc{};
            if (FAILED(adapter->EnumOutputs(i, &candidate.p))) return false;
            if (FAILED(candidate->GetDesc(&desc)) || !desc.AttachedToDesktop ||
                desc.DesktopCoordinates.left || desc.DesktopCoordinates.top) continue;
            Com<IDXGIOutput1> source;
            if (desc.Rotation != DXGI_MODE_ROTATION_IDENTITY ||
                FAILED(candidate->QueryInterface(__uuidof(IDXGIOutput1), source.address())) ||
                FAILED(source->DuplicateOutput(device.p, &output.p))) return false;
            break;
        }
        D3D11_TEXTURE2D_DESC t{};
        t.Width = width = w;
        t.Height = height = h;
        t.MipLevels = t.ArraySize = t.SampleDesc.Count = 1;
        t.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        t.Usage = D3D11_USAGE_STAGING;
        t.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        return SUCCEEDED(device->CreateTexture2D(&t, nullptr, &staging.p));
    }
};

Duplication* open_duplication(unsigned w, unsigned h) {
    auto* d = new (std::nothrow) Duplication();
    if (d && d->init(w, h)) return d;
    delete d;
    return nullptr;
}
void close_duplication(Duplication* d) { delete d; }

bool copy_desktop(Duplication* d, void* bits, bool& cursor) {
    DXGI_OUTDUPL_FRAME_INFO frame{};
    Com<IDXGIResource> resource;
    const HRESULT hr = d->output->AcquireNextFrame(d->ready ? 0 : 100, &frame, &resource.p);
    if (SUCCEEDED(hr)) {
        Com<ID3D11Texture2D> texture;
        bool ok = SUCCEEDED(resource->QueryInterface(__uuidof(ID3D11Texture2D), texture.address()));
        if (ok) {
            D3D11_TEXTURE2D_DESC desc{};
            texture->GetDesc(&desc);
            ok = desc.Width == d->width && desc.Height == d->height &&
                 desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM;
            if (ok && (!d->ready || frame.LastPresentTime.QuadPart))
                d->context->CopyResource(d->staging.p, texture.p);
        }
        if (FAILED(d->output->ReleaseFrame()) || !ok) return false;
        if (frame.LastMouseUpdateTime.QuadPart) d->pointer = frame.PointerPosition.Visible != FALSE;
        d->ready = true;
    } else if (hr != DXGI_ERROR_WAIT_TIMEOUT || !d->ready) return false;
    // La textura conserva el escritorio limpio aunque el cursor se dibuje en el DIB.
    cursor = d->pointer;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(d->context->Map(d->staging.p, 0, D3D11_MAP_READ, 0, &mapped))) return false;
    for (unsigned y = 0; y < d->height; ++y)
        std::memcpy(static_cast<BYTE*>(bits) + y * d->width * 4,
                    static_cast<const BYTE*>(mapped.pData) + y * mapped.RowPitch, d->width * 4);
    d->context->Unmap(d->staging.p, 0);
    return true;
}
