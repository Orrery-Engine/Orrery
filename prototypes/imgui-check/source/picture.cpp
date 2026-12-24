#include "picture.h"
#include <stdexcept>
#include <vector>
#include <wincodec.h>

using Microsoft::WRL::ComPtr;

static void check(HRESULT code, const char* what) {
    if (FAILED(code)) throw std::runtime_error(what);
}

static ComPtr<IWICImagingFactory> imaging() {
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)), "Windows imaging didn't start.");
    return factory;
}

Picture picture::read(ID3D11Device* device, const std::wstring& path) {
    auto factory = imaging();
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> plain;
    check(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder), "front-room.png couldn't be opened. It belongs in prototypes/editor.");
    check(decoder->GetFrame(0, &frame), "The picture has no frame.");
    check(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, frame.Get(), &plain), "The picture couldn't be converted.");
    UINT wide, tall;
    plain->GetSize(&wide, &tall);
    std::vector<BYTE> pixels(size_t(wide) * tall * 4);
    check(plain->CopyPixels(nullptr, wide * 4, UINT(pixels.size()), pixels.data()), "The picture couldn't be read.");

    CD3D11_TEXTURE2D_DESC about(DXGI_FORMAT_R8G8B8A8_UNORM, wide, tall, 1, 1);
    D3D11_SUBRESOURCE_DATA start{pixels.data(), wide * 4, 0};
    ComPtr<ID3D11Texture2D> texture;
    Picture picture{nullptr, float(wide), float(tall)};
    check(device->CreateTexture2D(&about, &start, &texture), "The picture didn't fit on the graphics card.");
    check(device->CreateShaderResourceView(texture.Get(), nullptr, &picture.texture), "The picture can't be drawn from.");
    return picture;
}

void picture::write(ID3D11Device* device, ID3D11Texture2D* from, const std::wstring& path) {
    D3D11_TEXTURE2D_DESC about;
    from->GetDesc(&about);
    about.Usage = D3D11_USAGE_STAGING;
    about.BindFlags = about.MiscFlags = 0;
    about.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> copy;
    ComPtr<ID3D11DeviceContext> context;
    check(device->CreateTexture2D(&about, nullptr, &copy), "The window's pixels couldn't be copied.");
    device->GetImmediateContext(&context);
    context->CopyResource(copy.Get(), from);
    D3D11_MAPPED_SUBRESOURCE mapped;
    check(context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &mapped), "The window's pixels couldn't be read.");

    auto factory = imaging();
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICBitmapSource> opaque;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    check(factory->CreateBitmapFromMemory(about.Width, about.Height, GUID_WICPixelFormat32bppRGBA, mapped.RowPitch, mapped.RowPitch * about.Height, static_cast<BYTE*>(mapped.pData), &bitmap), "The window's pixels couldn't be wrapped.");
    context->Unmap(copy.Get(), 0);
    // The window's alpha means nothing, and a viewer would show it.
    check(WICConvertBitmapSource(GUID_WICPixelFormat24bppBGR, bitmap.Get(), &opaque), "The window's pixels couldn't be converted.");
    check(factory->CreateStream(&stream), "No stream for the PNG.");
    check(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "The PNG can't be written there. Check that the folder exists.");
    check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "Windows has no PNG encoder.");
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "The PNG couldn't be started.");
    check(encoder->CreateNewFrame(&frame, nullptr), "The PNG couldn't be started.");
    check(frame->Initialize(nullptr), "The PNG couldn't be started.");
    check(frame->WriteSource(opaque.Get(), nullptr), "The PNG couldn't be written.");
    check(frame->Commit(), "The PNG couldn't be finished.");
    check(encoder->Commit(), "The PNG couldn't be finished.");
}
