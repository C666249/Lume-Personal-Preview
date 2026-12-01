#include "platform/windows/minimize_animation/dock_effect_shader.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <vector>
#include <set>
#include <string>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <cstdlib>
#include <cmath>
using Microsoft::WRL::ComPtr;
namespace {
void Check(bool value,const char* message) { if(!value){std::cerr<<message<<'\n';std::exit(1);} }
void Ok(HRESULT result,const char* message) { Check(SUCCEEDED(result),message); }
struct Constants { float window[4], icon[4], canvas[2], progress, edge, zoom, effect, pad[2]; };
static_assert(sizeof(Constants)==64);
constexpr UINT Size=512;
void Save(const std::filesystem::path& path,const std::vector<unsigned>& pixels) {
    BITMAPFILEHEADER header{}; BITMAPINFOHEADER info{};
    header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(info);
    header.bfSize=header.bfOffBits+Size*Size*4;
    info.biSize=sizeof(info);info.biWidth=Size;info.biHeight=-static_cast<LONG>(Size);
    info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;
    std::ofstream file(path,std::ios::binary);
    file.write(reinterpret_cast<const char*>(&header),sizeof(header));
    file.write(reinterpret_cast<const char*>(&info),sizeof(info));
    file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()*4);
    Check(bool(file),"write synthetic rendered frame");
}
}
int main(int argc,char** argv) {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    Ok(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context),"create offscreen WARP device");
    ComPtr<ID3DBlob> vertex,pixel,error;
    const auto compile=[&](const char* entry,const char* target,ComPtr<ID3DBlob>& result){
        const auto hr=D3DCompile(lume::platform::windows::dock_genie::Shader,
            sizeof(lume::platform::windows::dock_genie::Shader),nullptr,nullptr,nullptr,entry,target,D3DCOMPILE_ENABLE_STRICTNESS,0,&result,&error);
        if(FAILED(hr)&&error)std::cerr.write(static_cast<const char*>(error->GetBufferPointer()),error->GetBufferSize());
        Ok(hr,"compile production Dock shader");
    };
    compile("vs","vs_4_0",vertex);compile("ps","ps_4_0",pixel);
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    Ok(device->CreateVertexShader(vertex->GetBufferPointer(),vertex->GetBufferSize(),nullptr,&vs),"vertex shader");
    Ok(device->CreatePixelShader(pixel->GetBufferPointer(),pixel->GetBufferSize(),nullptr,&ps),"pixel shader");
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=Size;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> output,readback,picture;
    Ok(device->CreateTexture2D(&desc,nullptr,&output),"render texture");
    desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    Ok(device->CreateTexture2D(&desc,nullptr,&readback),"readback texture");
    std::vector<unsigned> image(Size*Size);
    for(unsigned y=0;y<Size;++y)for(unsigned x=0;x<Size;++x)
        image[y*Size+x]=0xff000000u|((x/32+y/32)%2 ? 0x42caa4u : 0x2479c4u);
    desc.Usage=D3D11_USAGE_IMMUTABLE;desc.CPUAccessFlags=0;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA input{image.data(),Size*4,0};
    Ok(device->CreateTexture2D(&desc,&input,&picture),"synthetic card texture");
    ComPtr<ID3D11ShaderResourceView> texture;ComPtr<ID3D11RenderTargetView> target;
    Ok(device->CreateShaderResourceView(picture.Get(),nullptr,&texture),"card view");
    Ok(device->CreateRenderTargetView(output.Get(),nullptr,&target),"target view");
    ComPtr<ID3D11Buffer> buffer;
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(Constants);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    Ok(device->CreateBuffer(&bd,nullptr,&buffer),"aligned constants");
    ComPtr<ID3D11RasterizerState> raster;D3D11_RASTERIZER_DESC rd{};
    rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
    Ok(device->CreateRasterizerState(&rd,&raster),"two-sided card");
    ComPtr<ID3D11SamplerState> sampler;D3D11_SAMPLER_DESC sd{};
    sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD=D3D11_FLOAT32_MAX;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
    Ok(device->CreateSamplerState(&sd,&sampler),"sampler");
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    context->VSSetShader(vs.Get(),nullptr,0);context->PSSetShader(ps.Get(),nullptr,0);
    context->VSSetConstantBuffers(0,1,buffer.GetAddressOf());context->PSSetConstantBuffers(0,1,buffer.GetAddressOf());
    context->PSSetShaderResources(0,1,texture.GetAddressOf());context->PSSetSamplers(0,1,sampler.GetAddressOf());
    context->RSSetState(raster.Get());context->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
    const D3D11_VIEWPORT viewport{0,0,float(Size),float(Size),0,1};context->RSSetViewports(1,&viewport);
    const std::array<const char*,5> names{"genie","spring","flip","fold","fade"};
    std::set<unsigned long long> distinct;
    if(argc>1)std::filesystem::create_directories(argv[1]);
    for(int edge=0;edge<4;++edge)for(int effect=0;effect<5;++effect){
        Constants c{{64,64,320,240},{410,425,30,30},{512,512},0,float(edge),0,float(effect),{0,0}};
        if(edge==1){c.icon[0]=410;c.icon[1]=16;}
        if(edge==2){c.icon[0]=16;c.icon[1]=410;}
        if(edge==3){c.icon[0]=460;c.icon[1]=410;}
        for(float t:{0.f,.2f,.35f,.7f,1.f}){
            c.progress=t;context->UpdateSubresource(buffer.Get(),0,nullptr,&c,0,0);
            const float clear[4]{};context->ClearRenderTargetView(target.Get(),clear);context->Draw(194,0);
            context->CopyResource(readback.Get(),output.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
            Ok(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped),"read rendered pixels");
            unsigned count=0,border=0;double mass=0;unsigned long long hash=1469598103934665603ull;
            for(unsigned y=0;y<Size;++y)for(unsigned x=0;x<Size;++x){
                const auto value=reinterpret_cast<const unsigned*>(static_cast<const char*>(mapped.pData)+y*mapped.RowPitch)[x];
                image[y*Size+x]=value;count+=(value>>24)>0;mass+=(value>>24)/255.;hash=(hash^value)*1099511628211ull;
                if(x==0||y==0||x==Size-1||y==Size-1)border+=(value>>24)>0;
            }
            context->Unmap(readback.Get(),0);
            Check(t!=0 || (count>76000&&count<77000),"first frame covers the original window");
            Check(t!=1 || count==0,"last minimized frame is fully transparent");
            Check(t==0 || t==1 || count>100,"intermediate frame remains visible on all Dock edges");
            Check(std::isfinite(mass),"finite frame energy");
            Check(border==0,"animation is not clipped against the canvas border");
            if(t==.35f&&edge==0)distinct.insert(hash);
            if(argc>1&&edge==0)Save(std::filesystem::path(argv[1])/(std::string(names[effect])+"-"+std::to_string(int(t*100))+".bmp"),image);
        }
    }
    Check(distinct.size()==5,"all five effects produce distinct intermediate geometry or opacity");
    std::cout<<"100 production shader frames passed; five effects across four Dock edges\n";
}
