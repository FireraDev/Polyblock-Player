#include "render.h"
#include "ui.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <wincodec.h>
#include <stdexcept>
#include <string>
using namespace DirectX;
using Microsoft::WRL::ComPtr;
namespace {
template<class T> using Ptr=ComPtr<T>;
Ptr<ID3D11Device> device;
Ptr<ID3D11DeviceContext> ctx;
Ptr<IDXGISwapChain> chain;
Ptr<ID3D11Texture2D> back;
Ptr<ID3D11RenderTargetView> target;
Ptr<ID3D11DepthStencilView> depth,shadow;
Ptr<ID3D11ShaderResourceView> mapView,sceneDepth,sceneColor;
Ptr<ID3D11RenderTargetView> shadedTarget;
Ptr<ID3D11PixelShader> finishShader;
Ptr<ID3D11SamplerState> sampler;
Ptr<ID3D11ShaderResourceView> grassView;
Ptr<ID3D11ShaderResourceView> noiseView;
Ptr<ID3D11SamplerState> grassSampler;
Ptr<ID3D11VertexShader> vs,sky,cast;
Ptr<ID3D11PixelShader> ps,gradient;
Ptr<ID3D11InputLayout> layout;
Ptr<ID3D11Buffer> vertices,constants;
Ptr<ID3D11RasterizerState> raster;
int width,height;
HWND window;
struct Lamps{XMFLOAT4 values[80];unsigned count,padding[3];};
static Lamps lamps{};
static XMFLOAT4 swimmer{};
struct Frame{XMMATRIX vp,light;V eye;float time;V forward;float aspect;Lamps lighting;XMFLOAT4 swimmer;};
static Ptr<ID3D11PixelShader> sparkShader;
static Ptr<ID3D11BlendState> glowBlend;
static Ptr<ID3D11DepthStencilState> readDepth;
static UINT sparkVertices;
struct Vertex{V p,n,tint;float mode;};
std::vector<Vertex> mesh;
void check(HRESULT hr){
    if(FAILED(hr))throw std::runtime_error("Graphics error "+std::to_string(hr));
}
// Wrap the noise lattice at each frequency so all mip levels tile seamlessly.
float grassNoise(float x,float y,int period,unsigned seed){
    auto lattice=[&](int i,int j){
        unsigned h=unsigned((i+period)%period)*0x9e3779b9u ^
                   unsigned((j+period)%period)*0x85ebca6bu ^ seed;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
        return float(h&65535)/32767.5f-1;
    };
    x*=period;y*=period;
    int i=int(floorf(x)),j=int(floorf(y));
    float u=x-i,v=y-j;
    u=u*u*(3-2*u);v=v*v*(3-2*v);
    return (1-v)*((1-u)*lattice(i,j)+u*lattice(i+1,j))
             +v*((1-u)*lattice(i,j+1)+u*lattice(i+1,j+1));
}
void makeGrass(){
    constexpr int size=512;
    std::vector<uint32_t> texels(size*size);
    for(int y=0;y<size;y++)for(int x=0;x<size;x++){
        float u=float(x)/size,v=float(y)/size;
        float a=u+.004f*grassNoise(u,v,96,11);
        float b=v+.004f*grassNoise(u,v,101,29);
        float grain=grassNoise(u,v,512,127);
        float field=grassNoise(a,b,139,73)+.39f*grassNoise(a,b,230,17);
        float blade=std::clamp(1.16f-1.94f*fabsf(field)+.26f*grain,0.f,1.f);
        float fleck=grain*9+grassNoise(u,v,38,13)*8;
        auto channel=[&](float c){return unsigned(std::clamp(c+fleck,0.f,255.f));};
        texels[y*size+x]=channel(22+51*blade)|(channel(33+96*blade)<<8)
                        |(channel(24+41*blade)<<16)|0xff000000u;
    }
    D3D11_TEXTURE2D_DESC d{};
    d.Width=d.Height=size;d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
    d.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
    Ptr<ID3D11Texture2D> tile;
    check(device->CreateTexture2D(&d,nullptr,&tile));
    ctx->UpdateSubresource(tile.Get(),0,nullptr,texels.data(),size*4,0);
    check(device->CreateShaderResourceView(tile.Get(),nullptr,&grassView));
    ctx->GenerateMips(grassView.Get());
    // Independent, seamless noise bands for the surface shaders.
    for(int y=0;y<size;y++)for(int x=0;x<size;x++){
        auto band=[&](int period,unsigned seed){
            return unsigned(127.5f+127.5f*grassNoise(float(x)/size,float(y)/size,period,seed));
        };
        texels[y*size+x]=band(8,17)|(band(31,52)<<8)|(band(109,68)<<16)|(band(512,21)<<24);
    }
    tile.Reset();
    check(device->CreateTexture2D(&d,nullptr,&tile));
    ctx->UpdateSubresource(tile.Get(),0,nullptr,texels.data(),size*4,0);
    check(device->CreateShaderResourceView(tile.Get(),nullptr,&noiseView));
    ctx->GenerateMips(noiseView.Get());
    D3D11_SAMPLER_DESC s{};
    s.Filter=D3D11_FILTER_ANISOTROPIC;s.MaxAnisotropy=8;
    s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
    s.MaxLOD=D3D11_FLOAT32_MAX;s.ComparisonFunc=D3D11_COMPARISON_NEVER;
    check(device->CreateSamplerState(&s,&grassSampler));
}
auto compile(const char* name,const char* type){
    Ptr<ID3DBlob> blob,err;
    auto hr=D3DCompileFromFile(L"scene.hlsl",nullptr,nullptr,name,type,D3DCOMPILE_ENABLE_STRICTNESS,0,&blob,&err);
    if(FAILED(hr)&&err)throw std::runtime_error((char*)err->GetBufferPointer());
    check(hr);return blob;
}
void makeDepth(int w,int h,Ptr<ID3D11DepthStencilView>& out,bool light){
    D3D11_TEXTURE2D_DESC d{};
    d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R32_TYPELESS;
    d.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
    Ptr<ID3D11Texture2D> t;
    check(device->CreateTexture2D(&d,nullptr,&t));
    D3D11_DEPTH_STENCIL_VIEW_DESC v{};
    v.Format=DXGI_FORMAT_D32_FLOAT;v.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
    check(device->CreateDepthStencilView(t.Get(),&v,&out));
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC s{};
        s.Format=DXGI_FORMAT_R32_FLOAT;s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;s.Texture2D.MipLevels=1;
        if(light)check(device->CreateShaderResourceView(t.Get(),&s,&mapView));
        else{
            check(device->CreateShaderResourceView(t.Get(),&s,sceneDepth.ReleaseAndGetAddressOf()));
            d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
            d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            Ptr<ID3D11Texture2D> color;
            check(device->CreateTexture2D(&d,nullptr,&color));
            check(device->CreateShaderResourceView(color.Get(),nullptr,sceneColor.ReleaseAndGetAddressOf()));
            check(device->CreateRenderTargetView(color.Get(),nullptr,shadedTarget.ReleaseAndGetAddressOf()));
        }
    }
}
V turn(V p,float yaw,float pitch=0,float roll=0){
    if(roll)p={p.x*cosf(roll)-p.y*sinf(roll),p.x*sinf(roll)+p.y*cosf(roll),p.z};
    float y=p.y*cosf(pitch)-p.z*sinf(pitch),z=p.y*sinf(pitch)+p.z*cosf(pitch);
    return {p.x*cosf(yaw)+z*sinf(yaw),y,z*cosf(yaw)-p.x*sinf(yaw)};
}
void cube(const Box& b,float yaw=0,float pitch=0,float roll=0){
    V tint{float(b.color>>16),float((b.color>>8)&255),float(b.color&255)};
    auto face=[&](V n,V u,V v,float r){
        V normal=turn(n,yaw,pitch,roll);
        for(auto p:{u+v,v-u,u-v,u-v,v-u,(u+v)*-1})
            mesh.push_back({b.c+normal*r+turn(p,yaw,pitch,roll),normal,tint*(1.f/255),float(b.material?b.material:int(b.kind))});
    };
    V x{b.h.x,0,0},y{0,b.h.y,0},z{0,0,b.h.z};
    for(float i:{-1.f,1.f}){
        face({i,0,0},y,z,b.h.x);face({0,i,0},x,z,b.h.y);face({0,0,i},x,y,b.h.z);
    }
}
// Elliptical head with softly beveled edges, built from rings around the vertical axis.
void head(V base,float yaw,unsigned color){
    V rgb=V{float(color>>16),float((color>>8)&255),float(color&255)}*(1.f/255);
    auto point=[&](int ring,int segment){
        constexpr float y[]={-.57f,-.53f,-.43f,.43f,.53f,.57f};
        constexpr float radius[]={.53f,.625f,.68f,.68f,.625f,.53f};
        constexpr float tilt[]={-.93f,-.61f,0,0,.61f,.93f};
        float a=segment*XM_2PI/24+yaw;
        float x=sinf(a),z=cosf(a),t=tilt[ring],h=sqrtf(1-t*t);
        return Vertex{base+V{x*radius[ring],y[ring],z*radius[ring]},V{x*h,t,z*h},rgb,0};
    };
    for(int i=0;i<24;i++){
        for(int j=0;j<5;j++){
            auto a=point(j,i),b=point(j,i+1),c=point(j+1,i),d=point(j+1,i+1);
            mesh.insert(mesh.end(),{a,b,c,b,d,c});
        }
        for(int ring:{0,5}){
            auto a=point(ring,i),b=point(ring,i+1),c=a;
            c.p.x=base.x;c.p.z=base.z;
            mesh.insert(mesh.end(),{a,b,c});
        }
    }
}
#include "wardrobe.inl"
template<class Pose> void figure(const Pose& w,unsigned id,int shirt=-1,bool sword=false,float slash=0){
    float yaw=w.facing;
    size_t figureStart=mesh.size();
    if(ui.seated)yaw=0;
    const Motion& m=w.motion;
    if(m.swimming)swimmer={w.feet.x,w.feet.z,w.feet.y,m.depth>4.85f?-1.f:m.paddle};
    float air=m.air,ground=1-air;
    float fall=m.leaped?std::clamp((m.airTime-.28f)/.18f,0.f,1.f):1.f;
    float phase=sinf(w.stride);
    float run=m.run*ground;
    float idle=sinf(w.time*2.1f+id)*ground*(1-m.run);
    float lateral=std::clamp(m.strafe,-1.f,1.f);
    float swing=run*(phase+.07f*sinf(3*w.stride))*(m.lean<-.45f?-1.f:1.f);
    float tilt=.105f*m.lean*ground+.07f*m.landing;
    tilt+=m.paddle*.48f+m.direction*.37f;
    float bank=-.08f*lateral*ground+.10f*m.paddle*sinf(m.strokes*3.14159f);
    float twist=-swing*.13f;
    float lift=.03f*idle+.075f*run*(1-phase*phase)-.125f*m.landing;
    // Head and shoulders inherit the root motion. Accessories follow the same rigid joint.
    if(ui.seated)lift=-1.5f;
    V waist{0,2+lift,0};
    auto body=[&](V p){return waist+turn(p-V{0,2,0},twist,tilt,bank);};
    auto part=[&](V offset,V size,uint32_t color,float angle=0.f,float roll=0.f){
        cube({w.feet+turn(offset,yaw),size*.5f,color,Box::Plain},yaw,angle,roll);
    };
    const unsigned colors[]={0x8857b7,0x197ad2,0xc53a34,0x139779,0xf48c25};
    const auto& look=styles[id==2?1:0];
    const unsigned gold=look.on?skinPalette[look.body]:0xffc532,navy=look.on?pantsPalette[look.pants]:0x233e64,
        blue=look.on?shirtPalette[look.shirt]:shirt<0?colors[id%5]:unsigned(shirt);
    cube({w.feet+turn(body({0,3,0}),yaw),{.99,1,.5},blue,Box::Plain},yaw+twist,tilt,bank);
    cube({w.feet+turn(body({0,2.22,0}),yaw),{1,.08,.51},0xfff1ce,Box::Plain},yaw+twist,tilt,bank);
    V skull=body({0,4,0})+V{0,.5f,0};
    head(w.feet+turn(skull,yaw),yaw,gold);
    if(look.on)wear(look,skull,body({0,3,0}),part);
    if(!look.on){
    part(skull+V{0,.55,0},{1.43,.37,1.36},0xe04532);
    part(skull+V{0,.43,.67},{1.5,.12,.68},0xbf3123);
    part(skull+V{0,-.17,.665},{.41,.06,.05},0x402418);
    part(skull+V{0,.53,-.685},{.64,.13,.05},0x902d22);
    }
    for(float s:{-1.f,1.f}){
        part(skull+V{s*.25f,.1,.64},{.09,look.on&&look.face==4&&s>0?.045f:.17f,.08},0x402418);
        part(skull+V{s*.215f,-.125f,.645f},{.06,.09,.06},0x402418);
        float a=s*(swing*.78f*(1-.42f*fabsf(lateral))+air*(.37f-.28f*fall));
        float b=-s*swing*.88f+idle*s*.07f-air*(2.91f-.74f*fall+s*.075f);
        float stroke=m.strokes*XM_PI+(s<0?XM_PI:0);
        a+=m.paddle*(.48f+.44f*sinf(stroke*2));
        b+=m.paddle*(-1.35f+1.28f*cosf(stroke));
        if(s>0)b+=(-1.48f-b)*m.tool;
        if(ui.seated){a=-XM_PIDIV2;b=-.25f;}
        if(ui.selected&&s>0)b=-1.48f;
        if(sword&&s>0)b=-1.24f-.32f*slash;
        V hip=waist+V{s*.5f,0,0},shoulder=body({s*1.48f,3.72f,0});
        float side=s*(fabsf(lateral)*fabsf(swing)*.24f+air*.09f);
        part(hip+turn({0,-.82f,0},0,a,side),{.95,1.66,.95},navy,a,side);
        part(hip+turn({0,-1.79f,.05f},0,a,side),{.96,.36,1.06},0x263143,a,side);
        float spread=s*((.045f+.024f*idle+.045f*run)*ground+air*(.28f+1.02f*fall));
        spread+=s*m.paddle*(.72f+.55f*sinf(stroke));
        auto arm=[&](float h,V size,unsigned tint){
            part(shoulder+turn({0,h,0},0,b,spread),size,tint,b,spread);
        };
        arm(-.22f,{.96,1,1},blue);
        arm(-.59f,{.98,.14,1.02},shirt>=0?unsigned(shirt):0xfff1ce);
        if(s>0&&w.equipped){
            for(int k=0;k<5;k++)
                part(shoulder+turn({0,-1.46f+k*.18f,.72f},0,b,spread),{.72,.10,.60},0xb576ff,b,spread);
        }
        arm(-1.22f,{.94,1,.96},gold);
        if(s>0&&sword){
            V hand=shoulder+turn({0,-1.82f,0},0,b,spread);
            float angle=.22f+1.36f*slash;
            auto blade=[&](V local,V size,unsigned color){
                part(hand+turn(local,0,angle),size,color,angle);
            };
            blade({0,0,0},{.22f,1.25f,.22f},0x372326);
            blade({0,-.63f,0},{.34f,.27f,.34f},0xf7b232);
            blade({0,.6f,0},{1.23f,.22f,.29f},0xf7b232);
            blade({0,2.22f,0},{.34f,3.07f,.14f},0xd5e9f6);
            blade({0,2.22f,-.08f},{.085f,2.95f,.03f},0x779ab4);
            blade({0,3.85f,0},{.19f,.22f,.11f},0xf5fcff);
        }else if(s>0&&ui.selected&&ui.gripSize.y>0)
            part(shoulder+turn({0,-1.96f,0},0,b,spread),ui.gripSize,ui.gripColor);
    }
    if(ui.seated){
        V pivot=w.feet-V{0,ui.seatTop,0};
        for(size_t i=figureStart;i<mesh.size();++i){
            auto& vertex=mesh[i];
            vertex.p=pivot+turn(vertex.p-pivot,w.facing,ui.seatPitch,ui.seatRoll);
            vertex.n=turn(vertex.n,w.facing,ui.seatPitch,ui.seatRoll);
        }
    }
}
XMVECTOR vec(V v){return XMVectorSet(v.x,v.y,v.z,0);}
}
void init(HWND hwnd){
    window=hwnd;
    DXGI_SWAP_CHAIN_DESC sd{};sd.BufferCount=2;sd.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.OutputWindow=hwnd;sd.Windowed=true;sd.SampleDesc.Count=1;
    sd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    auto create=[&](auto driver){
        if(!hwnd)return D3D11CreateDevice(nullptr,driver,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&ctx);
        return D3D11CreateDeviceAndSwapChain(nullptr,driver,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,
        D3D11_SDK_VERSION,&sd,&chain,&device,nullptr,&ctx);};
    if(FAILED(create(D3D_DRIVER_TYPE_HARDWARE)))check(create(D3D_DRIVER_TYPE_WARP));
    auto vertex=[&](const char* name,Ptr<ID3D11VertexShader>& out){
        auto b=compile(name,"vs_5_0");
        check(device->CreateVertexShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&out));return b;
    };
    auto pixel=[&](const char* name,Ptr<ID3D11PixelShader>& out){
        auto b=compile(name,"ps_5_0");
        check(device->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&out));
    };
    auto b=vertex("sceneVS",vs);vertex("skyVS",sky);vertex("shadowVS",cast);
    pixel("scenePS",ps);pixel("skyPS",gradient);pixel("finishPS",finishShader);
    pixel("sparkPS",sparkShader);
    D3D11_BLEND_DESC blend{};
    auto& rt=blend.RenderTarget[0];
    rt.BlendEnable=true;rt.SrcBlend=D3D11_BLEND_ONE;rt.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
    rt.SrcBlendAlpha=D3D11_BLEND_ZERO;rt.DestBlendAlpha=D3D11_BLEND_ONE;
    rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    check(device->CreateBlendState(&blend,&glowBlend));
    D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=true;ds.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    check(device->CreateDepthStencilState(&ds,&readDepth));
    D3D11_INPUT_ELEMENT_DESC fields[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12},
        {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,24}};
    check(device->CreateInputLayout(fields,3,b->GetBufferPointer(),b->GetBufferSize(),&layout));
    D3D11_BUFFER_DESC buf{};buf.BindFlags=D3D11_BIND_CONSTANT_BUFFER;buf.ByteWidth=sizeof(Frame);
    check(device->CreateBuffer(&buf,nullptr,&constants));
    makeDepth(2048,2048,shadow,true);
    makeGrass();
    D3D11_SAMPLER_DESC sm{};sm.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sm.AddressU=sm.AddressV=sm.AddressW=D3D11_TEXTURE_ADDRESS_BORDER;
    sm.BorderColor[0]=1;sm.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;
    check(device->CreateSamplerState(&sm,&sampler));
    D3D11_RASTERIZER_DESC rs{};rs.FillMode=D3D11_FILL_SOLID;rs.CullMode=D3D11_CULL_NONE;rs.DepthClipEnable=true;
    check(device->CreateRasterizerState(&rs,&raster));
}
static void drawScene(V eye,V f,V focus,float time);
static void drawScene(V eye,V f,V focus,float time){
    static size_t capacity=0;
    if(!capacity||mesh.size()>capacity){
        vertices.Reset();capacity=mesh.size()+1024;
        D3D11_BUFFER_DESC d{};d.ByteWidth=UINT(capacity*sizeof(Vertex));d.Usage=D3D11_USAGE_DYNAMIC;
        d.BindFlags=D3D11_BIND_VERTEX_BUFFER;d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        check(device->CreateBuffer(&d,nullptr,&vertices));
    }
    D3D11_MAPPED_SUBRESOURCE m;check(ctx->Map(vertices.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m));
    if(!mesh.empty())memcpy(m.pData,mesh.data(),sizeof(Vertex)*mesh.size());
    ctx->Unmap(vertices.Get(),0);
    float aspect=float(width)/height;
    auto up=vec({0,1,0});
    // Snap light-space coordinates to the shadow texel grid to prevent crawling.
    V center=focus;
    Frame data{XMMatrixLookToLH(vec(eye),vec(f),up)*XMMatrixPerspectiveFovLH(XMConvertToRadians(70),aspect,.08f,400),
        XMMatrixLookAtLH(vec(center+V{-56,100,-42}),vec(center),up)*XMMatrixOrthographicLH(126,126,1,240),eye,time,f,aspect};
    XMFLOAT4 anchor;
    XMStoreFloat4(&anchor,data.light.r[3]);
    anchor.x=roundf(anchor.x*1024)/1024;
    anchor.y=roundf(anchor.y*1024)/1024;
    data.light.r[3]=XMLoadFloat4(&anchor);
    data.lighting=lamps;
    data.swimmer=swimmer;swimmer={};
    ctx->UpdateSubresource(constants.Get(),0,nullptr,&data,0,0);
    ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());
    ctx->RSSetState(raster.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT stride=sizeof(Vertex),offset=0;
    ctx->IASetVertexBuffers(0,1,vertices.GetAddressOf(),&stride,&offset);
    ctx->IASetInputLayout(layout.Get());
    auto view=[](float x,float y){D3D11_VIEWPORT v{0,0,x,y,0,1};ctx->RSSetViewports(1,&v);};
    ID3D11ShaderResourceView* none=nullptr;
    ctx->PSSetShaderResources(0,1,&none);
    ctx->OMSetRenderTargets(0,nullptr,shadow.Get());view(2048,2048);
    ctx->ClearDepthStencilView(shadow.Get(),D3D11_CLEAR_DEPTH,1,0);
    ctx->VSSetShader(cast.Get(),nullptr,0);ctx->PSSetShader(nullptr,nullptr,0);
    UINT opaque=UINT(mesh.size())-sparkVertices;
    ctx->Draw(opaque,0);
    view(float(width),float(height));
    ctx->OMSetRenderTargets(1,shadedTarget.GetAddressOf(),nullptr);
    ctx->VSSetShader(sky.Get(),nullptr,0);ctx->PSSetShader(gradient.Get(),nullptr,0);
    ctx->Draw(3,0);
    ctx->OMSetRenderTargets(1,shadedTarget.GetAddressOf(),depth.Get());
    ctx->ClearDepthStencilView(depth.Get(),D3D11_CLEAR_DEPTH,1,0);
    ctx->PSSetSamplers(0,1,sampler.GetAddressOf());ctx->PSSetShaderResources(0,1,mapView.GetAddressOf());
    ctx->PSSetSamplers(1,1,grassSampler.GetAddressOf());ctx->PSSetShaderResources(1,1,grassView.GetAddressOf());
    ctx->PSSetShaderResources(2,1,noiseView.GetAddressOf());
    ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
    ctx->Draw(opaque,0);
    // Resolve before translucent particles and the D2D HUD so text stays sharp.
    ctx->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
    ID3D11ShaderResourceView* inputs[]={sceneColor.Get(),sceneDepth.Get()};
    ctx->PSSetShaderResources(3,2,inputs);
    ctx->VSSetShader(sky.Get(),nullptr,0);ctx->PSSetShader(finishShader.Get(),nullptr,0);
    ctx->Draw(3,0);
    inputs[0]=inputs[1]=nullptr;
    ctx->PSSetShaderResources(3,2,inputs);
    if(sparkVertices){
        ctx->OMSetRenderTargets(1,target.GetAddressOf(),depth.Get());
        ctx->VSSetShader(vs.Get(),nullptr,0);
        ctx->OMSetDepthStencilState(readDepth.Get(),0);
        ctx->OMSetBlendState(glowBlend.Get(),nullptr,~0u);
        ctx->PSSetShader(sparkShader.Get(),nullptr,0);
        ctx->Draw(sparkVertices,opaque);
        ctx->OMSetBlendState(nullptr,nullptr,~0u);
        ctx->OMSetDepthStencilState(nullptr,0);
    }
    ctx->OMSetRenderTargets(0,nullptr,nullptr);
}
#include "frame.inl"
