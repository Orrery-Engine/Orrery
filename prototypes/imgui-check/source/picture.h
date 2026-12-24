#pragma once
// PNG files in and out, through the imaging library that comes with Windows.
#include <d3d11.h>
#include <string>
#include <wrl/client.h>

struct Picture {
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture;
    float wide, tall;
};

namespace picture {
    Picture read(ID3D11Device* device, const std::wstring& path);
    void write(ID3D11Device* device, ID3D11Texture2D* from, const std::wstring& path);
}
