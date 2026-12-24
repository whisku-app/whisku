#pragma once
// The cat drawn by the GPU on Windows (Direct3D 11): GpuGraphics takes the same calls as the GDI+ Graphics the drawing
// code uses (it's generic over its canvas), and fills shapes the way the Mac's GPUCanvas does: each path is flattened
// on the CPU (GDI+ does that), counted into the stencil as a fan of triangles, then one rectangle paints where the count
// says inside; edges are smoothed by 4× multisampling. Lines are turned into their outline by GDI+ (Widen) and filled
// the same way. The clip is the stencil's top bit. Gradients and other brushes are painted by GDI+ into a small picture
// and laid on; text too. A frame is read back into the layered window's bitmap, so the window works as it always did.
//
// Off unless asked for (setting "GPU", or WHISKU_GPU=1). If Direct3D 11 can't start, Whisku draws with GDI+ as today.

#include <windows.h>
#include <gdiplus.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <vector>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <cmath>
#include <cstring>
#include <algorithm>

class GpuGraphics {
public:
    // MARK: Shared Direct3D objects

    struct Device {
        ID3D11Device* dev = nullptr;
        ID3D11DeviceContext* ctx = nullptr;
        ID3D11VertexShader* vsPos = nullptr;
        ID3D11VertexShader* vsPosUV = nullptr;
        ID3D11InputLayout* layoutPos = nullptr;
        ID3D11InputLayout* layoutPosUV = nullptr;
        ID3D11PixelShader* psColor = nullptr;
        ID3D11PixelShader* psImage = nullptr;
        ID3D11PixelShader* psHead = nullptr;
        ID3D11PixelShader* psFade = nullptr;
        ID3D11BlendState* blendNormal = nullptr;
        ID3D11BlendState* blendDestIn = nullptr;
        ID3D11BlendState* blendCopy = nullptr;
        ID3D11BlendState* blendNone = nullptr;   // stencil only: no color written
        ID3D11RasterizerState* raster = nullptr;
        ID3D11DepthStencilState *windNonZero = nullptr, *windEvenOdd = nullptr, *windAny = nullptr, *cover = nullptr,
            *inClip = nullptr, *clipSet = nullptr, *clipClear = nullptr, *clipCut = nullptr, *clipCutInside = nullptr,
            *clearCount = nullptr;
        ID3D11SamplerState *nearest = nullptr, *smooth = nullptr;
        ID3D11Buffer* box = nullptr;      // vertex constants: the pass's box (origin, size) in frame pixels
        ID3D11Buffer* pixel = nullptr;    // pixel constants (64 bytes)
        bool ok = false;
        UINT samples = 4;
        std::string problem;    // why it couldn't start (for the checks' reports)
        std::string adapter;    // the graphics card's name ("Microsoft Basic Render Driver" is the CPU, not a GPU)
        // Direct3D drawn by the CPU (no usable graphics card: virtual machines, some remote desktops). Measured on GitHub's
        // runner (run 51397876182): 10-20 times GDI+'s time a frame, so the app keeps GDI+ there; checks may still use it.
        bool software = false;

        static Device& shared() {
            static Device d;
            static bool tried = false;
            if (!tried) { tried = true; d.ok = d.start(); }
            return d;
        }

        static const char* source() {
            return R"HLSL(
cbuffer Box : register(b0) { float4 box; };   // origin xy, size zw (frame pixels)
cbuffer Px : register(b1) { float4 p0; float4 p1; float4 p2; float4 p3; };
struct VOut { float4 pos : SV_Position; float2 dev : TEXCOORD0; float2 uv : TEXCOORD1; };
VOut vsPos(float2 p : POSITION) {
    float2 q = (p - box.xy) / box.zw;
    VOut o; o.pos = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); o.dev = p; o.uv = 0; return o;
}
VOut vsPosUV(float2 p : POSITION, float2 uv : TEXCOORD0) {
    float2 q = (p - box.xy) / box.zw;
    VOut o; o.pos = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); o.dev = p; o.uv = uv; return o;
}
float4 psColor(VOut i) : SV_Target { return p0; }   // premultiplied
Texture2D tex : register(t0);
SamplerState smp : register(s0);
float4 psImage(VOut i) : SV_Target { return tex.Sample(smp, i.uv) * p0.x; }
// An arm's fade as destination-in, exactly CatRenderer::LayerFade: p0 = from.xy, to.xy (frame pixels); p1 = start, end,
// mid, midAlpha; p2.x = soft (1) or straight (0).
float4 psFade(VOut i) : SV_Target {
    float2 d = p0.zw - p0.xy;
    float t = dot(i.dev - p0.xy, d) / max(dot(d, d), 1e-6);
    float a;
    if (t <= p1.x) a = 0;
    else if (t >= p1.y) a = 1;
    else if (p2.x > 0.5) a = t < p1.z ? p1.w * (t - p1.x) / max(p1.z - p1.x, 1e-6) : p1.w + (1 - p1.w) * (t - p1.z) / max(p1.y - p1.z, 1e-6);
    else a = (t - p1.x) / max(p1.y - p1.x, 1e-6);
    return float4(a, a, a, a);
}
// The head paint: uv is the head-local point (cat units, before the tilt); p0, p1, p2: the head's turn (rows); p3.x:
// alpha. Four samples a pixel, each found on the ball on its own (as the Mac's fHead).
static const float SIDE = 47.5, UP = 40, DOWN = 30, DEEP = 29.6, SPAN = 1.7, REACH = 1.72;
float3 headMap(float2 l) {
    float3 a = p0.xyz * l.x + p1.xyz * l.y, c = p2.xyz;
    float bestZ = -1e9; float3 bestP = 0; float bestB = UP; bool found = false;
    [unroll] for (int h = 0; h < 2; h++) {
        float b = h == 0 ? UP : DOWN;
        float3 dd = float3(1 / (SIDE * SIDE), 1 / (b * b), 1 / (DEEP * DEEP));
        float A = dot(c * c, dd), B = 2 * dot(a * c, dd), C = dot(a * a, dd) - 1;
        float disc = B * B - 4 * A * C;
        if (disc >= 0) {
            float z = (-B + sqrt(disc)) / (2 * A);
            float3 p = a + z * c;
            bool own = h == 0 ? p.y <= 0 : p.y >= 0;
            if (own && z > bestZ) { bestZ = z; bestP = p; bestB = b; found = true; }
        }
    }
    if (!found) return float3(0, 0, 0);
    // The face map: the point on the unit ball, laid flat by the equal-area map centred on the face (HeadBall).
    float3 q = float3(bestP.x / SIDE, bestP.y / bestB, bestP.z / DEEP);
    float2 f = q.xy * sqrt(2 / max(1e-6, 1 + q.z));
    if (length(f) > REACH) return float3(0, 0, 0);
    float uu = f.x / (2 * SPAN) + 0.5, vv = f.y / (2 * SPAN) + 0.5;
    float3 n = normalize(float3(bestP.x / (SIDE * SIDE), bestP.y / (bestB * bestB), bestP.z / (DEEP * DEEP)));
    return float3(uu, vv, smoothstep(0.0, 0.12, dot(n, normalize(c))));
}
float4 psHead(VOut i) : SV_Target {
    float2 dx = ddx(i.uv), dy = ddy(i.uv);
    const float2 offs[4] = { float2(-0.125, -0.375), float2(0.375, -0.125), float2(0.125, 0.375), float2(-0.375, 0.125) };
    float4 sum = 0;
    [unroll] for (int k = 0; k < 4; k++) {
        float2 l = i.uv + dx * offs[k].x + dy * offs[k].y;
        float3 m = headMap(l);
        if (m.z > 0) {
            float3 mx = headMap(l + dx * 0.5), my = headMap(l + dy * 0.5);
            float2 gx = mx.z > 0 ? mx.xy - m.xy : float2(0, 0), gy = my.z > 0 ? my.xy - m.xy : float2(0, 0);
            sum += tex.SampleGrad(smp, m.xy, gx, gy) * m.z;
        }
    }
    return sum * 0.25 * p3.x;
}
)HLSL";
        }

        bool start() {
            D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
            D3D_FEATURE_LEVEL got;
            // Loaded by hand, so Whisku doesn't load Direct3D at all unless the GPU is asked for.
            HMODULE d3d = LoadLibraryW(L"d3d11.dll");
            auto create = d3d ? (PFN_D3D11_CREATE_DEVICE)GetProcAddress(d3d, "D3D11CreateDevice") : nullptr;
            if (!create) { problem = "d3d11.dll is missing"; return false; }
            const HRESULT made = create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 3,
                                        D3D11_SDK_VERSION, &dev, &got, &ctx);
            if (FAILED(made)) { char t[64]; snprintf(t, sizeof t, "no Direct3D 11 device (0x%08lX)", (unsigned long)made); problem = t; return false; }
            IDXGIDevice* dx = nullptr;
            if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dx)) && dx) {
                IDXGIAdapter* a = nullptr;
                DXGI_ADAPTER_DESC desc = {};
                if (SUCCEEDED(dx->GetAdapter(&a)) && a && SUCCEEDED(a->GetDesc(&desc))) {
                    software = desc.VendorId == 0x1414 && desc.DeviceId == 0x8C;   // Microsoft Basic Render Driver
                    IDXGIAdapter1* a1 = nullptr;
                    DXGI_ADAPTER_DESC1 d1 = {};
                    if (SUCCEEDED(a->QueryInterface(__uuidof(IDXGIAdapter1), (void**)&a1)) && a1) {
                        if (SUCCEEDED(a1->GetDesc1(&d1)) && (d1.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) software = true;
                        a1->Release();
                    }
                    char name[256] = {};
                    WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof name - 1, nullptr, nullptr);
                    char t[320]; snprintf(t, sizeof t, "%s, feature level %d.%d%s", name, (got >> 12) & 0xF, (got >> 8) & 0xF,
                                          software ? " (software)" : "");
                    adapter = t;
                }
                if (a) a->Release();
                dx->Release();
            }
            UINT q = 0;
            if (FAILED(dev->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, 4, &q)) || q == 0) samples = 1;
            q = 0;
            if (FAILED(dev->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, 4, &q)) || q == 0) samples = 1;
            // Shaders compiled at start (d3dcompiler_47 comes with Windows 10), loaded by hand so nothing extra links in.
            HMODULE lib = LoadLibraryW(L"d3dcompiler_47.dll");
            if (!lib) { problem = "d3dcompiler_47.dll is missing"; return false; }
            using Compile = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT,
                                             ID3DBlob**, ID3DBlob**);
            auto compile = (Compile)GetProcAddress(lib, "D3DCompile");
            if (!compile) { problem = "D3DCompile is missing"; return false; }
            const char* src = source();
            auto blob = [&](const char* entry, const char* target) -> ID3DBlob* {
                ID3DBlob *code = nullptr, *errors = nullptr;
                HRESULT hr = compile(src, strlen(src), "gpu", nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
                if (FAILED(hr) && problem.empty()) {
                    problem = std::string("shader ") + entry + " didn't compile";
                    if (errors) problem += std::string(": ") + std::string((const char*)errors->GetBufferPointer(), errors->GetBufferSize());
                }
                if (errors) errors->Release();
                return SUCCEEDED(hr) ? code : nullptr;
            };
            ID3DBlob* vsPosCode = blob("vsPos", "vs_4_0");
            ID3DBlob* vsPosUVCode = blob("vsPosUV", "vs_4_0");
            if (!vsPosCode || !vsPosUVCode) return false;
            dev->CreateVertexShader(vsPosCode->GetBufferPointer(), vsPosCode->GetBufferSize(), nullptr, &vsPos);
            dev->CreateVertexShader(vsPosUVCode->GetBufferPointer(), vsPosUVCode->GetBufferSize(), nullptr, &vsPosUV);
            D3D11_INPUT_ELEMENT_DESC pos[] = { { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
            D3D11_INPUT_ELEMENT_DESC posUV[] = { { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                                                 { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
            dev->CreateInputLayout(pos, 1, vsPosCode->GetBufferPointer(), vsPosCode->GetBufferSize(), &layoutPos);
            dev->CreateInputLayout(posUV, 2, vsPosUVCode->GetBufferPointer(), vsPosUVCode->GetBufferSize(), &layoutPosUV);
            vsPosCode->Release(); vsPosUVCode->Release();
            auto ps = [&](const char* entry, ID3D11PixelShader** out) {
                ID3DBlob* b = blob(entry, "ps_4_0");
                if (!b) return false;
                dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, out);
                b->Release();
                return *out != nullptr;
            };
            if (!ps("psColor", &psColor) || !ps("psImage", &psImage) || !ps("psHead", &psHead) || !ps("psFade", &psFade)) return false;
            auto blend = [&](int kind, ID3D11BlendState** out) {
                D3D11_BLEND_DESC d = {};
                auto& r = d.RenderTarget[0];
                r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_ONE;   // valid values even where blending is off
                r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_ZERO;
                r.BlendOp = r.BlendOpAlpha = D3D11_BLEND_OP_ADD;
                r.RenderTargetWriteMask = kind == 3 ? 0 : D3D11_COLOR_WRITE_ENABLE_ALL;
                if (kind != 3) {
                    r.BlendEnable = TRUE;
                    r.BlendOp = r.BlendOpAlpha = D3D11_BLEND_OP_ADD;
                    if (kind == 0) { r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_ONE; r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; }
                    if (kind == 1) { r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_ZERO; r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_SRC_ALPHA; }
                    if (kind == 2) { r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_ONE; r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_ZERO; }
                }
                dev->CreateBlendState(&d, out);
            };
            blend(0, &blendNormal); blend(1, &blendDestIn); blend(2, &blendCopy); blend(3, &blendNone);
            D3D11_RASTERIZER_DESC rd = {};
            rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.MultisampleEnable = TRUE; rd.DepthClipEnable = FALSE;
            rd.ScissorEnable = FALSE;
            dev->CreateRasterizerState(&rd, &raster);
            // Stencil: the top bit says "inside the clip"; the low 7 bits count windings (as the Mac).
            auto ds = [&](D3D11_COMPARISON_FUNC fn, UINT8 read, UINT8 write, D3D11_STENCIL_OP passFront, D3D11_STENCIL_OP passBack,
                          ID3D11DepthStencilState** out) {
                D3D11_DEPTH_STENCIL_DESC d = {};
                d.DepthEnable = FALSE; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; d.DepthFunc = D3D11_COMPARISON_ALWAYS;
                d.StencilEnable = TRUE; d.StencilReadMask = read; d.StencilWriteMask = write;
                d.FrontFace = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, passFront, fn };
                d.BackFace = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, passBack, fn };
                dev->CreateDepthStencilState(&d, out);
            };
            ds(D3D11_COMPARISON_EQUAL, 0x80, 0x7F, D3D11_STENCIL_OP_INCR, D3D11_STENCIL_OP_DECR, &windNonZero);
            ds(D3D11_COMPARISON_EQUAL, 0x80, 0x01, D3D11_STENCIL_OP_INVERT, D3D11_STENCIL_OP_INVERT, &windEvenOdd);
            ds(D3D11_COMPARISON_EQUAL, 0x80, 0x7F, D3D11_STENCIL_OP_REPLACE, D3D11_STENCIL_OP_REPLACE, &windAny);
            ds(D3D11_COMPARISON_NOT_EQUAL, 0x7F, 0x7F, D3D11_STENCIL_OP_ZERO, D3D11_STENCIL_OP_ZERO, &cover);
            ds(D3D11_COMPARISON_EQUAL, 0x80, 0x00, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, &inClip);
            ds(D3D11_COMPARISON_ALWAYS, 0x00, 0x80, D3D11_STENCIL_OP_REPLACE, D3D11_STENCIL_OP_REPLACE, &clipSet);
            ds(D3D11_COMPARISON_ALWAYS, 0x00, 0x80, D3D11_STENCIL_OP_ZERO, D3D11_STENCIL_OP_ZERO, &clipClear);
            ds(D3D11_COMPARISON_EQUAL, 0x7F, 0x80, D3D11_STENCIL_OP_ZERO, D3D11_STENCIL_OP_ZERO, &clipCut);
            ds(D3D11_COMPARISON_NOT_EQUAL, 0x7F, 0x80, D3D11_STENCIL_OP_ZERO, D3D11_STENCIL_OP_ZERO, &clipCutInside);
            ds(D3D11_COMPARISON_ALWAYS, 0x00, 0x7F, D3D11_STENCIL_OP_ZERO, D3D11_STENCIL_OP_ZERO, &clearCount);
            D3D11_SAMPLER_DESC sd = {};
            sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
            sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
            sd.MaxLOD = D3D11_FLOAT32_MAX;
            dev->CreateSamplerState(&sd, &nearest);
            sd.Filter = D3D11_FILTER_ANISOTROPIC; sd.MaxAnisotropy = 16;
            dev->CreateSamplerState(&sd, &smooth);
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            dev->CreateBuffer(&bd, nullptr, &box);
            bd.ByteWidth = 64;
            dev->CreateBuffer(&bd, nullptr, &pixel);
            struct Named { const char* name; const void* p; };
            const Named objects[] = { { "vsPos", vsPos }, { "vsPosUV", vsPosUV }, { "layoutPos", layoutPos }, { "layoutPosUV", layoutPosUV },
                { "psColor", psColor }, { "psImage", psImage }, { "psHead", psHead }, { "psFade", psFade },
                { "blendNormal", blendNormal }, { "blendDestIn", blendDestIn }, { "blendCopy", blendCopy }, { "blendNone", blendNone },
                { "raster", raster }, { "windNonZero", windNonZero }, { "windEvenOdd", windEvenOdd }, { "windAny", windAny },
                { "cover", cover }, { "inClip", inClip }, { "clipSet", clipSet }, { "clipClear", clipClear }, { "clipCut", clipCut },
                { "clipCutInside", clipCutInside }, { "clearCount", clearCount }, { "nearest", nearest }, { "smooth", smooth },
                { "box", box }, { "pixel", pixel } };
            for (const Named& n : objects) if (!n.p) { problem = std::string("Direct3D couldn't make ") + n.name; return false; }
            return true;
        }
    };

    // MARK: Targets

    /// Where drawing goes: the frame, or a layer (an arm with its paint, faded as one).
    struct Target {
        ID3D11Texture2D* color = nullptr;       // multisampled (or single-sampled when samples is 1)
        ID3D11RenderTargetView* rtv = nullptr;
        ID3D11Texture2D* depth = nullptr;
        ID3D11DepthStencilView* dsv = nullptr;
        ID3D11Texture2D* resolved = nullptr;    // single-sampled, readable by shaders
        ID3D11ShaderResourceView* srv = nullptr;
        RECT box{};                             // frame pixels
        int appliedClip = -1;
        RECT clipBox{};            // where the clip bit was last set (frame pixels); outside it the bit is clear
        bool hasClipBox = false;
        bool ok() const { return color && rtv && depth && dsv && resolved && srv; }
        void release() {
            for (IUnknown* p : std::initializer_list<IUnknown*>{ color, rtv, depth, dsv, resolved, srv }) if (p) p->Release();
            *this = Target();
        }
    };

    explicit GpuGraphics(Device& d) : d_(d) { layerPool_.reserve(32); }   // the pool never moves while layers point into it

    /// For the checks: called with each picture a non-solid brush is painted into (frame pixels from x0, y0).
    std::function<void(Gdiplus::Bitmap&, float, float)> onBrushPicture;

    /// Stops the GPU for good (this frame and every later one are drawn by GDI+): a resource couldn't be made, or the
    /// device was lost (driver update, sleep, a graphics card removed).
    void fail(const std::string& why) {
        if (d_.ok) d_.problem = "stopped: " + why;
        d_.ok = false;
    }
    ~GpuGraphics() {
        frame_.release();
        for (auto& l : layerPool_) l.release();
        if (staging_) staging_->Release();
        if (vb_) vb_->Release();
        for (auto& kv : textures_) kv.second.release();
    }

    static bool available() { return Device::shared().ok; }

    // MARK: A frame

    /// Starts a frame of w × h pixels.
    /// Starts a frame w × h; false: the GPU can't draw it (draw this frame with GDI+).
    bool begin(int w, int h) {
        if (!d_.ok) return false;
        if (w != w_ || h != h_ || !frame_.ok() || !staging_) {
            frame_.release();
            for (auto& l : layerPool_) l.release();
            layerPool_.clear();
            if (staging_) { staging_->Release(); staging_ = nullptr; }
            w_ = w; h_ = h;
            frame_ = makeTarget(RECT{ 0, 0, w, h });
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            d_.dev->CreateTexture2D(&td, nullptr, &staging_);
            if (!frame_.ok() || !staging_) { fail("the frame's textures couldn't be made"); w_ = h_ = 0; return false; }
        }
        layersUsed_ = 0;
        state_ = State();
        states_.clear();
        targets_.assign(1, &frame_);
        frame_.appliedClip = -1;
        verts_.clear();
        bind(frame_, true);
        return true;
    }

    /// How long the last end() waited for the GPU to finish the frame and hand it back (ms): the rest of a frame's time is
    /// the CPU's own work.
    double lastWaitMs = 0;

    /// Ends the frame and copies it into `bits` (premultiplied BGRA, w × h, rows top first), as GDI+ would have drawn it.
    /// False: the GPU stopped during the frame and `bits` is unchanged (draw this frame with GDI+).
    bool end(void* bits) {
        while (targets_.size() > 1) popLayer();
        if (!d_.ok) return false;
        flushVertices();
        resolve(frame_);
        d_.ctx->CopyResource(staging_, frame_.resolved);
        D3D11_MAPPED_SUBRESOURCE m;
        LARGE_INTEGER w0, w1, f;
        QueryPerformanceCounter(&w0);
        const HRESULT mapped = d_.ctx->Map(staging_, 0, D3D11_MAP_READ, 0, &m);
        QueryPerformanceCounter(&w1);
        QueryPerformanceFrequency(&f);
        lastWaitMs = (double)(w1.QuadPart - w0.QuadPart) * 1000.0 / (double)f.QuadPart;
        if (FAILED(mapped)) {
            char t[64];
            snprintf(t, sizeof t, "the frame couldn't be read back (device 0x%08lX)", (unsigned long)d_.dev->GetDeviceRemovedReason());
            fail(t);
            return false;
        }
        for (int y = 0; y < h_; ++y) std::memcpy((BYTE*)bits + (size_t)y * w_ * 4, (BYTE*)m.pData + (size_t)y * m.RowPitch, (size_t)w_ * 4);
        d_.ctx->Unmap(staging_, 0);
        return true;
    }

    // MARK: GDI+'s calls (the ones the drawing code uses)

    Gdiplus::GraphicsState Save() { states_.push_back(state_); return (Gdiplus::GraphicsState)states_.size(); }
    Gdiplus::Status Restore(Gdiplus::GraphicsState s) {
        if (s == 0 || s > states_.size()) return Gdiplus::InvalidParameter;
        state_ = states_[s - 1];
        states_.resize(s - 1);
        return Gdiplus::Ok;
    }
    Gdiplus::Status TranslateTransform(Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::MatrixOrder o = Gdiplus::MatrixOrderPrepend) {
        Gdiplus::Matrix m; get(m); m.Translate(x, y, o); set(m); return Gdiplus::Ok;
    }
    Gdiplus::Status RotateTransform(Gdiplus::REAL a, Gdiplus::MatrixOrder o = Gdiplus::MatrixOrderPrepend) {
        Gdiplus::Matrix m; get(m); m.Rotate(a, o); set(m); return Gdiplus::Ok;
    }
    Gdiplus::Status ScaleTransform(Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::MatrixOrder o = Gdiplus::MatrixOrderPrepend) {
        Gdiplus::Matrix m; get(m); m.Scale(x, y, o); set(m); return Gdiplus::Ok;
    }
    Gdiplus::Status MultiplyTransform(const Gdiplus::Matrix* x, Gdiplus::MatrixOrder o = Gdiplus::MatrixOrderPrepend) {
        Gdiplus::Matrix m; get(m); m.Multiply(x, o); set(m); return Gdiplus::Ok;
    }
    Gdiplus::Status ResetTransform() { Gdiplus::Matrix m; set(m); return Gdiplus::Ok; }
    Gdiplus::Status GetTransform(Gdiplus::Matrix* m) const { get(*m); return Gdiplus::Ok; }
    Gdiplus::Status SetTransform(const Gdiplus::Matrix* m) { set(*m); return Gdiplus::Ok; }

    Gdiplus::Status SetSmoothingMode(Gdiplus::SmoothingMode v) { smoothing_ = v; return Gdiplus::Ok; }
    Gdiplus::SmoothingMode GetSmoothingMode() const { return smoothing_; }
    Gdiplus::Status SetPixelOffsetMode(Gdiplus::PixelOffsetMode v) { pixelOffset_ = v; return Gdiplus::Ok; }
    Gdiplus::PixelOffsetMode GetPixelOffsetMode() const { return pixelOffset_; }
    Gdiplus::Status SetTextRenderingHint(Gdiplus::TextRenderingHint v) { text_ = v; return Gdiplus::Ok; }
    Gdiplus::TextRenderingHint GetTextRenderingHint() const { return text_; }
    Gdiplus::Status SetInterpolationMode(Gdiplus::InterpolationMode v) { interp_ = v; return Gdiplus::Ok; }
    Gdiplus::InterpolationMode GetInterpolationMode() const { return interp_; }
    Gdiplus::Status SetCompositingQuality(Gdiplus::CompositingQuality v) { quality_ = v; return Gdiplus::Ok; }
    Gdiplus::CompositingQuality GetCompositingQuality() const { return quality_; }
    Gdiplus::Status Clear(const Gdiplus::Color&) { return Gdiplus::Ok; }   // each frame starts clear
    Gdiplus::Unit GetPageUnit() const { return Gdiplus::UnitDisplay; }
    Gdiplus::REAL GetPageScale() const { return 1.0f; }
    Gdiplus::REAL GetDpiX() const { return 96.0f; }
    Gdiplus::REAL GetDpiY() const { return 96.0f; }
    Gdiplus::Status Flush(Gdiplus::FlushIntention = Gdiplus::FlushIntentionFlush) { return Gdiplus::Ok; }

    Gdiplus::Status SetClip(const Gdiplus::GraphicsPath* path, Gdiplus::CombineMode mode = Gdiplus::CombineModeReplace) {
        std::unique_ptr<Gdiplus::GraphicsPath> p(path->Clone());
        p->Transform(&matrix());
        return pushClip(std::move(p), mode);
    }
    Gdiplus::Status SetClip(const Gdiplus::RectF& r, Gdiplus::CombineMode mode = Gdiplus::CombineModeReplace) {
        auto p = std::make_unique<Gdiplus::GraphicsPath>();
        p->AddRectangle(r);
        p->Transform(&matrix());
        return pushClip(std::move(p), mode);
    }
    Gdiplus::Status SetClip(const Gdiplus::Rect& r, Gdiplus::CombineMode mode = Gdiplus::CombineModeReplace) {
        return SetClip(Gdiplus::RectF((float)r.X, (float)r.Y, (float)r.Width, (float)r.Height), mode);
    }
    Gdiplus::Status SetClip(const Gdiplus::Region* region, Gdiplus::CombineMode mode = Gdiplus::CombineModeReplace) {
        // The region as the rectangles that make it up, in frame pixels.
        Gdiplus::Matrix m; get(m);
        INT n = (INT)region->GetRegionScansCount(&m);
        std::vector<Gdiplus::RectF> rs(std::max(1, n));
        region->GetRegionScans(&m, rs.data(), &n);
        auto p = std::make_unique<Gdiplus::GraphicsPath>(Gdiplus::FillModeWinding);
        for (int i = 0; i < n; ++i) p->AddRectangle(rs[i]);
        return pushClip(std::move(p), mode);
    }
    Gdiplus::Status ResetClip() { state_.clips.clear(); state_.clipID = 0; return Gdiplus::Ok; }

    Gdiplus::Status FillPath(const Gdiplus::Brush* b, const Gdiplus::GraphicsPath* path) {
        std::unique_ptr<Gdiplus::GraphicsPath> p(path->Clone());
        p->Transform(&matrix());
        fillDevice(*p, b);
        return Gdiplus::Ok;
    }
    Gdiplus::Status DrawPath(const Gdiplus::Pen* pen, const Gdiplus::GraphicsPath* path) {
        std::unique_ptr<Gdiplus::GraphicsPath> p(path->Clone());
        p->Widen(pen, &matrix(), 0.2f);   // the line's outline, in frame pixels
        p->SetFillMode(Gdiplus::FillModeWinding);
        Gdiplus::SolidBrush brush(penColor(pen));
        fillDevice(*p, &brush);
        return Gdiplus::Ok;
    }
    Gdiplus::Status FillEllipse(const Gdiplus::Brush* b, Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h) {
        Gdiplus::GraphicsPath p; p.AddEllipse(x, y, w, h); return FillPath(b, &p);
    }
    Gdiplus::Status FillEllipse(const Gdiplus::Brush* b, const Gdiplus::RectF& r) { return FillEllipse(b, r.X, r.Y, r.Width, r.Height); }
    Gdiplus::Status DrawEllipse(const Gdiplus::Pen* pen, Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h) {
        Gdiplus::GraphicsPath p; p.AddEllipse(x, y, w, h); return DrawPath(pen, &p);
    }
    Gdiplus::Status DrawEllipse(const Gdiplus::Pen* pen, const Gdiplus::RectF& r) { return DrawEllipse(pen, r.X, r.Y, r.Width, r.Height); }
    Gdiplus::Status DrawLine(const Gdiplus::Pen* pen, Gdiplus::REAL x1, Gdiplus::REAL y1, Gdiplus::REAL x2, Gdiplus::REAL y2) {
        Gdiplus::GraphicsPath p; p.AddLine(x1, y1, x2, y2); return DrawPath(pen, &p);
    }
    Gdiplus::Status DrawLine(const Gdiplus::Pen* pen, const Gdiplus::PointF& a, const Gdiplus::PointF& b) { return DrawLine(pen, a.X, a.Y, b.X, b.Y); }
    Gdiplus::Status DrawLines(const Gdiplus::Pen* pen, const Gdiplus::PointF* pts, INT n) {
        Gdiplus::GraphicsPath p; p.AddLines(pts, n); return DrawPath(pen, &p);
    }
    Gdiplus::Status DrawBezier(const Gdiplus::Pen* pen, const Gdiplus::PointF& a, const Gdiplus::PointF& b, const Gdiplus::PointF& c,
                               const Gdiplus::PointF& e) {
        Gdiplus::GraphicsPath p; p.AddBezier(a, b, c, e); return DrawPath(pen, &p);
    }
    Gdiplus::Status DrawBezier(const Gdiplus::Pen* pen, Gdiplus::REAL x1, Gdiplus::REAL y1, Gdiplus::REAL x2, Gdiplus::REAL y2,
                               Gdiplus::REAL x3, Gdiplus::REAL y3, Gdiplus::REAL x4, Gdiplus::REAL y4) {
        Gdiplus::GraphicsPath p; p.AddBezier(x1, y1, x2, y2, x3, y3, x4, y4); return DrawPath(pen, &p);
    }
    Gdiplus::Status DrawArc(const Gdiplus::Pen* pen, const Gdiplus::RectF& r, Gdiplus::REAL start, Gdiplus::REAL sweep) {
        Gdiplus::GraphicsPath p; p.AddArc(r, start, sweep); return DrawPath(pen, &p);
    }
    Gdiplus::Status DrawArc(const Gdiplus::Pen* pen, Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h,
                            Gdiplus::REAL start, Gdiplus::REAL sweep) {
        Gdiplus::GraphicsPath p; p.AddArc(x, y, w, h, start, sweep); return DrawPath(pen, &p);
    }
    Gdiplus::Status DrawCurve(const Gdiplus::Pen* pen, const Gdiplus::PointF* pts, INT n, Gdiplus::REAL tension = 0.5f) {
        Gdiplus::GraphicsPath p; p.AddCurve(pts, n, tension); return DrawPath(pen, &p);
    }
    Gdiplus::Status FillRectangle(const Gdiplus::Brush* b, const Gdiplus::RectF& r) {
        Gdiplus::GraphicsPath p; p.AddRectangle(r); return FillPath(b, &p);
    }
    Gdiplus::Status FillRectangle(const Gdiplus::Brush* b, Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h) {
        return FillRectangle(b, Gdiplus::RectF(x, y, w, h));
    }
    Gdiplus::Status FillPolygon(const Gdiplus::Brush* b, const Gdiplus::PointF* pts, INT n) {
        Gdiplus::GraphicsPath p(Gdiplus::FillModeAlternate); p.AddPolygon(pts, n); return FillPath(b, &p);
    }
    Gdiplus::Status FillRegion(const Gdiplus::Brush* b, const Gdiplus::Region* region) {
        Gdiplus::Matrix m; get(m);
        INT n = (INT)region->GetRegionScansCount(&m);
        std::vector<Gdiplus::RectF> rs(std::max(1, n));
        region->GetRegionScans(&m, rs.data(), &n);
        Gdiplus::GraphicsPath p(Gdiplus::FillModeWinding);
        for (int i = 0; i < n; ++i) p.AddRectangle(rs[i]);
        fillDevice(p, b);
        return Gdiplus::Ok;
    }

    /// A picture laid on, pixel for pixel or scaled (the keyboard's saved pictures): uploaded each time, as its pixels may
    /// have changed since.
    Gdiplus::Status DrawImage(Gdiplus::Image* img, const Gdiplus::Rect& dst, INT sx, INT sy, INT sw, INT sh, Gdiplus::Unit,
                              const Gdiplus::ImageAttributes* = nullptr, Gdiplus::DrawImageAbort = nullptr, VOID* = nullptr) {
        auto* bmp = static_cast<Gdiplus::Bitmap*>(img);
        Gdiplus::Rect r(sx, sy, sw, sh);
        Gdiplus::BitmapData data;
        if (bmp->LockBits(&r, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) return Gdiplus::GenericError;
        Tex& t = uploadTexture(img, sw, sh, data.Scan0, (UINT)data.Stride);
        bmp->UnlockBits(&data);
        PointF4 c[4] = { { (float)dst.X, (float)dst.Y, 0, 0 }, { (float)(dst.X + dst.Width), (float)dst.Y, 1, 0 },
                         { (float)dst.X, (float)(dst.Y + dst.Height), 0, 1 }, { (float)(dst.X + dst.Width), (float)(dst.Y + dst.Height), 1, 1 } };
        drawTextureQuad(t.srv, c, true, interp_ != Gdiplus::InterpolationModeNearestNeighbor);
        return Gdiplus::Ok;
    }

    /// Text: drawn once by GDI+ into a picture at this scale, then laid on (the Mac does the same with Core Text).
    Gdiplus::Status DrawString(const WCHAR* s, INT len, const Gdiplus::Font* font, const Gdiplus::PointF& at, const Gdiplus::Brush* b) {
        Gdiplus::RectF box;
        measure().MeasureString(s, len, font, at, &box);
        return drawText(s, len, font, box, nullptr, b, true);
    }
    Gdiplus::Status DrawString(const WCHAR* s, INT len, const Gdiplus::Font* font, const Gdiplus::RectF& r, const Gdiplus::StringFormat* f,
                               const Gdiplus::Brush* b) {
        return drawText(s, len, font, r, f, b, false);
    }
    Gdiplus::Status MeasureString(const WCHAR* s, INT len, const Gdiplus::Font* font, const Gdiplus::PointF& at, Gdiplus::RectF* box) {
        return measure().MeasureString(s, len, font, at, box);
    }
    Gdiplus::Status MeasureString(const WCHAR* s, INT len, const Gdiplus::Font* font, const Gdiplus::RectF& r, const Gdiplus::StringFormat* f,
                                  Gdiplus::RectF* box, INT* chars = nullptr, INT* lines = nullptr) {
        return measure().MeasureString(s, len, font, r, f, box, chars, lines);
    }
    Gdiplus::Status MeasureString(const WCHAR* s, INT len, const Gdiplus::Font* font, const Gdiplus::PointF& at, const Gdiplus::StringFormat* f,
                                  Gdiplus::RectF* box) {
        return measure().MeasureString(s, len, font, at, f, box);
    }

    // MARK: Layers (an arm with its paint: drawn on its own, faded from the chest, laid on)

    /// Starts a layer covering `box` (frame pixels).
    void pushLayer(RECT box) {
        flushVertices();
        box.left = std::max(0L, box.left); box.top = std::max(0L, box.top);
        box.right = std::min((LONG)w_, box.right); box.bottom = std::min((LONG)h_, box.bottom);
        if (box.right <= box.left || box.bottom <= box.top) box = RECT{ 0, 0, 1, 1 };
        // Padded to 32-pixel steps (from the top left), so a moving arm reuses a few texture sizes.
        box.right = box.left + ((box.right - box.left + 31) / 32) * 32;
        box.bottom = box.top + ((box.bottom - box.top + 31) / 32) * 32;
        Target* t = nullptr;
        for (size_t i = layersUsed_; i < layerPool_.size(); ++i) {
            const RECT& b = layerPool_[i].box;
            if (b.right - b.left == box.right - box.left && b.bottom - b.top == box.bottom - box.top) {
                std::swap(layerPool_[i], layerPool_[layersUsed_]); t = &layerPool_[layersUsed_]; break;
            }
        }
        if (!t) {
            if (layerPool_.size() > 24) { for (size_t i = layersUsed_; i < layerPool_.size(); ++i) layerPool_[i].release();
                                          layerPool_.resize(layersUsed_); }
            Target made = makeTarget(box);
            if (!made.ok()) {   // the GPU stops; drawing carries on into the frame, which end() then drops
                made.release();
                fail("a layer's textures couldn't be made");
                targets_.push_back(&frame_);
                return;
            }
            layerPool_.push_back(made);
            std::swap(layerPool_.back(), layerPool_[layersUsed_]);
            t = &layerPool_[layersUsed_];
        }
        ++layersUsed_;
        t->box = box;
        t->appliedClip = -1;
        targets_.push_back(t);
        bind(*t, true);
    }

    /// Fades the layer in along `from` → `to` (frame pixels; the fade's numbers as the GDI+ ArmLayer's), lays it on
    /// inside the clip, and goes back to drawing on what's under it.
    void popLayer(Gdiplus::PointF from = {}, Gdiplus::PointF to = {}, const float* fade = nullptr) {
        if (targets_.size() < 2) return;
        Target* layer = targets_.back();
        if (layer == &frame_ || !d_.ok) { targets_.pop_back(); bind(*targets_.back(), false); return; }   // see pushLayer
        if (fade) {
            flushVertices();
            // Destination-in: every pixel times the fade at its place.
            float px[16] = { from.X, from.Y, to.X, to.Y, fade[0], fade[1], fade[2], fade[3], fade[4], 0, 0, 0, 0, 0, 0, 0 };
            d_.ctx->UpdateSubresource(d_.pixel, 0, nullptr, px, 0, 0);
            float b4[4] = { (float)layer->box.left, (float)layer->box.top, (float)(layer->box.right - layer->box.left),
                            (float)(layer->box.bottom - layer->box.top) };
            drawQuadDevice(b4[0], b4[1], b4[0] + b4[2], b4[1] + b4[3], d_.psFade, d_.blendDestIn, d_.inClip, 0x80, false);
        }
        flushVertices();
        resolve(*layer);
        targets_.pop_back();
        bind(*targets_.back(), false);
        const RECT& b = layer->box;
        PointF4 c[4] = { { (float)b.left, (float)b.top, 0, 0 }, { (float)b.right, (float)b.top, 1, 0 },
                         { (float)b.left, (float)b.bottom, 0, 1 }, { (float)b.right, (float)b.bottom, 1, 1 } };
        drawTextureQuad(layer->srv, c, false, false);
    }

    // MARK: Look paint pictures (made on the GPU, laid on the head, body, legs and tail)

    struct Tex { ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* srv = nullptr; int w = 0, h = 0;
                 void release() { if (srv) srv->Release(); if (t) t->Release(); *this = Tex(); } };

    /// A picture w × h drawn by `draw` with this canvas's calls (look paint), returned as a texture with mipmaps. Can be
    /// called in the middle of a frame: the frame's target, transform and clip are put back after.
    template <class Draw> Tex renderPicture(int w, int h, Draw draw) {
        Tex out;
        if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return out;
        Target t = makeTarget(RECT{ 0, 0, w, h });
        if (!t.ok()) { t.release(); fail("a picture's textures couldn't be made"); return out; }
        const State savedState = state_;
        const std::vector<State> savedStates = states_;
        targets_.push_back(&t);
        bind(t, true);
        state_ = State();
        states_.clear();
        draw(*this);
        resolve(t);
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w; td.Height = h; td.MipLevels = 0; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        if (SUCCEEDED(d_.dev->CreateTexture2D(&td, nullptr, &out.t))) {
            d_.ctx->CopySubresourceRegion(out.t, 0, 0, 0, 0, t.resolved, 0, nullptr);
            d_.dev->CreateShaderResourceView(out.t, nullptr, &out.srv);
            if (out.srv) d_.ctx->GenerateMips(out.srv);
            out.w = w; out.h = h;
        }
        if (!out.srv) { out.release(); fail("a picture's texture couldn't be made"); }
        t.release();
        targets_.pop_back();
        state_ = savedState;
        states_ = savedStates;
        if (!targets_.empty()) bind(*targets_.back(), false);
        return out;
    }

    /// A union of triangles (user units, in threes) sent in batches: beginUnion, then addUnion for each batch, then
    /// endUnion lays `color` once over everything any triangle covers. Overlaps count once, even across batches, and
    /// there's no winding count to overflow.
    /// The clip mustn't change between beginUnion and endUnion (each batch and the cover use the clip as it is then).
    void beginUnion() { unionAny_ = false; unionBox_[0] = unionBox_[1] = 1e30f; unionBox_[2] = unionBox_[3] = -1e30f; }
    void addUnion(const std::vector<Gdiplus::PointF>& tris) {
        if (tris.size() < 3) return;
        Gdiplus::REAL e[6];
        matrix().GetElements(e);
        std::vector<Gdiplus::PointF> dev;
        dev.reserve(tris.size() - tris.size() % 3);
        for (size_t i = 0; i + 2 < tris.size(); i += 3) {
            for (size_t k = i; k < i + 3; ++k) {
                const float x = e[0] * tris[k].X + e[2] * tris[k].Y + e[4], y = e[1] * tris[k].X + e[3] * tris[k].Y + e[5];
                unionBox_[0] = std::min(unionBox_[0], x); unionBox_[1] = std::min(unionBox_[1], y);
                unionBox_[2] = std::max(unionBox_[2], x); unionBox_[3] = std::max(unionBox_[3], y);
                dev.emplace_back(x, y);
            }
        }
        applyClip();
        drawPos(dev, d_.psColor, d_.blendNone, d_.windAny, 0x81);
        unionAny_ = true;
    }
    void endUnion(Gdiplus::Color color) {
        if (!unionAny_) return;
        unionAny_ = false;
        applyClip();
        setColor(color, state_.alpha);
        drawQuadDevice(std::floor(unionBox_[0]) - 1, std::floor(unionBox_[1]) - 1, std::ceil(unionBox_[2]) + 1, std::ceil(unionBox_[3]) + 1,
                       d_.psColor, d_.blendNormal, d_.cover, 0);
    }

    /// A textured triangle mesh in the current space (x, y user units; u, v 0…1), inside the clip, smoothed.
    void drawMesh(ID3D11ShaderResourceView* srv, const std::vector<float>& xyuv) {
        Gdiplus::Matrix m; get(m);
        Gdiplus::REAL e[6]; m.GetElements(e);
        std::vector<PointF4> v;
        v.reserve(xyuv.size() / 4);
        for (size_t i = 0; i + 3 < xyuv.size(); i += 4) {
            const float x = xyuv[i], y = xyuv[i + 1];
            v.push_back({ e[0] * x + e[2] * y + e[4], e[1] * x + e[3] * y + e[5], xyuv[i + 2], xyuv[i + 3] });
        }
        drawTextured(srv, v, true);
    }

    /// The head paint on the head ball: `rows` its turn (r0, r1, r2), placed at `center` turned by `tilt` (user units).
    void drawHeadBall(ID3D11ShaderResourceView* srv, const float rows[9], Gdiplus::PointF center, float tilt) {
        flushVertices();
        applyClip();
        const float c = std::cos(tilt), s = std::sin(tilt);
        Gdiplus::Matrix m; get(m);
        Gdiplus::REAL e[6]; m.GetElements(e);
        auto at = [&](float lx, float ly) {
            const float x = center.X + lx * c - ly * s, y = center.Y + lx * s + ly * c;
            return PointF4{ e[0] * x + e[2] * y + e[4], e[1] * x + e[3] * y + e[5], lx, ly };
        };
        PointF4 q[4] = { at(-52, -52), at(52, -52), at(-52, 52), at(52, 52) };
        float px[16] = { rows[0], rows[1], rows[2], 0, rows[3], rows[4], rows[5], 0, rows[6], rows[7], rows[8], 0, state_.alpha, 0, 0, 0 };
        d_.ctx->UpdateSubresource(d_.pixel, 0, nullptr, px, 0, 0);
        std::vector<PointF4> v = { q[0], q[1], q[2], q[1], q[3], q[2] };
        draw(v, d_.psHead, srv, d_.smooth, d_.blendNormal, d_.inClip, 0x80);
    }

private:
    struct PointF4 { float x, y, u, v; };
    struct Clip { std::shared_ptr<Gdiplus::GraphicsPath> path; Gdiplus::CombineMode mode; Gdiplus::RectF bounds; };
    struct State {
        Gdiplus::REAL m[6] = { 1, 0, 0, 1, 0, 0 };
        std::vector<Clip> clips;
        int clipID = 0;
        float alpha = 1;
    };

    Device& d_;
    int w_ = 0, h_ = 0;
    Target frame_;
    std::vector<Target> layerPool_;
    size_t layersUsed_ = 0;
    std::vector<Target*> targets_;
    ID3D11Texture2D* staging_ = nullptr;
    State state_;
    std::vector<State> states_;
    int nextClipID_ = 1;
    Gdiplus::SmoothingMode smoothing_ = Gdiplus::SmoothingModeAntiAlias;
    Gdiplus::PixelOffsetMode pixelOffset_ = Gdiplus::PixelOffsetModeHalf;
    Gdiplus::TextRenderingHint text_ = Gdiplus::TextRenderingHintAntiAlias;
    Gdiplus::InterpolationMode interp_ = Gdiplus::InterpolationModeHighQualityBicubic;
    Gdiplus::CompositingQuality quality_ = Gdiplus::CompositingQualityHighQuality;
    std::vector<float> verts_;   // not used for batching yet
    ID3D11Buffer* vb_ = nullptr;
    UINT vbBytes_ = 0;
    UINT vbUsed_ = 0;   // bytes of vb_ written since its last discard
    std::unordered_map<long long, Tex> textures_;   // pictures uploaded each time (keyboard, text, brushes), by size
    std::unique_ptr<Gdiplus::Bitmap> measureBitmap_;
    std::unique_ptr<Gdiplus::Graphics> measure_;

    Gdiplus::Matrix& matrix() {   // a member, not a static: GDI+ objects must go before GDI+ shuts down
        if (!matrix_) matrix_ = std::make_unique<Gdiplus::Matrix>();
        matrix_->SetElements(state_.m[0], state_.m[1], state_.m[2], state_.m[3], state_.m[4], state_.m[5]);
        return *matrix_;
    }
    std::unique_ptr<Gdiplus::Matrix> matrix_;
    bool unionAny_ = false;
    float unionBox_[4] = {};   // the union's box so far, frame pixels: x0, y0, x1, y1
    void get(Gdiplus::Matrix& m) const { m.SetElements(state_.m[0], state_.m[1], state_.m[2], state_.m[3], state_.m[4], state_.m[5]); }
    void set(const Gdiplus::Matrix& m) { m.GetElements(state_.m); }

    Gdiplus::Graphics& measure() {
        if (!measure_) {
            measureBitmap_ = std::make_unique<Gdiplus::Bitmap>(1, 1, PixelFormat32bppPARGB);
            measure_ = std::make_unique<Gdiplus::Graphics>(measureBitmap_.get());
        }
        measure_->SetTextRenderingHint(text_);
        Gdiplus::Matrix m; get(m);
        measure_->SetTransform(&m);
        return *measure_;
    }

    static Gdiplus::Color penColor(const Gdiplus::Pen* pen) {
        Gdiplus::Color c; pen->GetColor(&c); return c;
    }

    Target makeTarget(RECT box) {
        Target t;
        t.box = box;
        const UINT w = box.right - box.left, h = box.bottom - box.top;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = d_.samples; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
        d_.dev->CreateTexture2D(&td, nullptr, &t.color);
        d_.dev->CreateRenderTargetView(t.color, nullptr, &t.rtv);
        td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        d_.dev->CreateTexture2D(&td, nullptr, &t.depth);
        d_.dev->CreateDepthStencilView(t.depth, nullptr, &t.dsv);
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        d_.dev->CreateTexture2D(&td, nullptr, &t.resolved);
        d_.dev->CreateShaderResourceView(t.resolved, nullptr, &t.srv);
        return t;
    }

    void bind(Target& t, bool clear) {
        d_.ctx->OMSetRenderTargets(1, &t.rtv, t.dsv);
        D3D11_VIEWPORT vp = { 0, 0, (float)(t.box.right - t.box.left), (float)(t.box.bottom - t.box.top), 0, 1 };
        d_.ctx->RSSetViewports(1, &vp);
        d_.ctx->RSSetState(d_.raster);
        float b4[4] = { (float)t.box.left, (float)t.box.top, (float)(t.box.right - t.box.left), (float)(t.box.bottom - t.box.top) };
        d_.ctx->UpdateSubresource(d_.box, 0, nullptr, b4, 0, 0);
        d_.ctx->VSSetConstantBuffers(0, 1, &d_.box);
        d_.ctx->PSSetConstantBuffers(1, 1, &d_.pixel);
        if (clear) {
            const float zero[4] = { 0, 0, 0, 0 };
            d_.ctx->ClearRenderTargetView(t.rtv, zero);
            d_.ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_STENCIL, 1, 0);
            t.appliedClip = -1;
            t.hasClipBox = false;
        }
    }

    void resolve(Target& t) {
        if (d_.samples > 1) d_.ctx->ResolveSubresource(t.resolved, 0, t.color, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
        else d_.ctx->CopyResource(t.resolved, t.color);
    }

    void flushVertices() {}

    // MARK: Drawing primitives

    /// Puts vertices in the dynamic vertex buffer and draws them with the given shaders and states.
    template <class V>
    void drawRaw(const std::vector<V>& v, bool uv, ID3D11PixelShader* ps, ID3D11ShaderResourceView* srv, ID3D11SamplerState* smp,
                 ID3D11BlendState* blend, ID3D11DepthStencilState* dss, UINT ref) {
        if (v.empty()) return;
        const UINT bytes = (UINT)(v.size() * sizeof(V));
        if (bytes > vbBytes_) {
            if (vb_) vb_->Release();
            vbBytes_ = std::max<UINT>(bytes, 4u << 20);
            vbUsed_ = vbBytes_;   // a new buffer starts with a discard
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = vbBytes_; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            d_.dev->CreateBuffer(&bd, nullptr, &vb_);
        }
        D3D11_MAPPED_SUBRESOURCE m;
        // Each draw's vertices go after the last one's (no overwrite: nothing the GPU still needs is touched); only a full
        // buffer is thrown away for a fresh one (discard), so the driver doesn't rename the buffer for every draw.
        const UINT start = (vbUsed_ + (UINT)sizeof(V) - 1) / (UINT)sizeof(V) * (UINT)sizeof(V);
        const bool fits = start + bytes <= vbBytes_;
        if (FAILED(d_.ctx->Map(vb_, 0, fits ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
        const UINT offset = fits ? start : 0;
        std::memcpy((BYTE*)m.pData + offset, v.data(), bytes);
        d_.ctx->Unmap(vb_, 0);
        vbUsed_ = offset + bytes;
        const UINT stride = sizeof(V);
        d_.ctx->IASetVertexBuffers(0, 1, &vb_, &stride, &offset);
        d_.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        d_.ctx->IASetInputLayout(uv ? d_.layoutPosUV : d_.layoutPos);
        d_.ctx->VSSetShader(uv ? d_.vsPosUV : d_.vsPos, nullptr, 0);
        d_.ctx->PSSetShader(ps, nullptr, 0);
        if (srv) d_.ctx->PSSetShaderResources(0, 1, &srv);
        if (smp) d_.ctx->PSSetSamplers(0, 1, &smp);
        const float factor[4] = { 0, 0, 0, 0 };
        d_.ctx->OMSetBlendState(blend, factor, 0xFFFFFFFF);
        d_.ctx->OMSetDepthStencilState(dss, ref);
        d_.ctx->Draw((UINT)v.size(), 0);
        if (srv) { ID3D11ShaderResourceView* none = nullptr; d_.ctx->PSSetShaderResources(0, 1, &none); }
    }
    void draw(const std::vector<PointF4>& v, ID3D11PixelShader* ps, ID3D11ShaderResourceView* srv, ID3D11SamplerState* smp,
              ID3D11BlendState* blend, ID3D11DepthStencilState* dss, UINT ref) {
        drawRaw(v, true, ps, srv, smp, blend, dss, ref);
    }
    void drawPos(const std::vector<Gdiplus::PointF>& v, ID3D11PixelShader* ps, ID3D11BlendState* blend, ID3D11DepthStencilState* dss, UINT ref) {
        drawRaw(v, false, ps, nullptr, nullptr, blend, dss, ref);
    }

    void setColor(const Gdiplus::Color& c, float alpha) {
        const float a = c.GetA() / 255.0f * alpha;
        float px[16] = { c.GetR() / 255.0f * a, c.GetG() / 255.0f * a, c.GetB() / 255.0f * a, a };
        d_.ctx->UpdateSubresource(d_.pixel, 0, nullptr, px, 0, 0);
    }

    /// A rectangle (frame pixels) as two triangles, clamped to the current target.
    void drawQuadDevice(float x0, float y0, float x1, float y1, ID3D11PixelShader* ps, ID3D11BlendState* blend,
                        ID3D11DepthStencilState* dss, UINT ref, bool clamp = true) {
        const RECT& b = targets_.back()->box;
        if (clamp) { x0 = std::max(x0, (float)b.left); y0 = std::max(y0, (float)b.top); x1 = std::min(x1, (float)b.right); y1 = std::min(y1, (float)b.bottom); }
        if (x1 <= x0 || y1 <= y0) return;
        std::vector<Gdiplus::PointF> v = { { x0, y0 }, { x1, y0 }, { x0, y1 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
        drawPos(v, ps, blend, dss, ref);
    }

    /// The path (frame pixels) as triangle fans, and its box.
    static bool fans(Gdiplus::GraphicsPath& path, std::vector<Gdiplus::PointF>& tri, Gdiplus::RectF& box) {
        path.Flatten(nullptr, 0.2f);
        const INT n = path.GetPointCount();
        if (n < 3) return false;
        std::vector<Gdiplus::PointF> pts(n);
        std::vector<BYTE> types(n);
        path.GetPathPoints(pts.data(), n);
        path.GetPathTypes(types.data(), n);
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        size_t start = 0;
        auto flush = [&](size_t end) {   // [start, end)
            if (end - start >= 3) for (size_t i = start + 1; i + 1 < end; ++i) { tri.push_back(pts[start]); tri.push_back(pts[i]); tri.push_back(pts[i + 1]); }
        };
        for (INT i = 0; i < n; ++i) {
            const BYTE t = types[i] & Gdiplus::PathPointTypePathTypeMask;
            if (t == Gdiplus::PathPointTypeStart && (size_t)i > start) { flush(i); start = i; }
            x0 = std::min(x0, pts[i].X); y0 = std::min(y0, pts[i].Y); x1 = std::max(x1, pts[i].X); y1 = std::max(y1, pts[i].Y);
            if (types[i] & Gdiplus::PathPointTypeCloseSubpath) { flush(i + 1); start = i + 1; }
        }
        flush(n);
        box = Gdiplus::RectF(x0, y0, x1 - x0, y1 - y0);
        return !tri.empty();
    }

    // MARK: Clip in the stencil

    Gdiplus::Status pushClip(std::unique_ptr<Gdiplus::GraphicsPath> p, Gdiplus::CombineMode mode) {
        if (mode == Gdiplus::CombineModeReplace) state_.clips.clear();
        Gdiplus::RectF bounds;
        p->GetBounds(&bounds);
        state_.clips.push_back({ std::shared_ptr<Gdiplus::GraphicsPath>(p.release()), mode, bounds });
        state_.clipID = nextClipID_++;
        return Gdiplus::Ok;
    }

    void applyClip() {
        Target& t = *targets_.back();
        if (t.appliedClip == state_.clipID) return;
        t.appliedClip = state_.clipID;
        // Only the clip's own box is touched (as on the Mac): the old clip's box is cleared (outside it the bit is already
        // clear), then the new box is set and cut by each clip path.
        if (t.hasClipBox) {
            drawQuadDevice((float)t.clipBox.left, (float)t.clipBox.top, (float)t.clipBox.right, (float)t.clipBox.bottom,
                           d_.psColor, d_.blendNone, d_.clipClear, 0);
            t.hasClipBox = false;
        }
        const RECT& b = t.box;
        float x0 = (float)b.left, y0 = (float)b.top, x1 = (float)b.right, y1 = (float)b.bottom;
        for (const Clip& c : state_.clips) {   // an exclude clip can't make the box smaller
            if (c.mode == Gdiplus::CombineModeExclude) continue;
            x0 = std::max(x0, c.bounds.X); y0 = std::max(y0, c.bounds.Y);
            x1 = std::min(x1, c.bounds.GetRight()); y1 = std::min(y1, c.bounds.GetBottom());
        }
        x0 = std::floor(x0); y0 = std::floor(y0); x1 = std::ceil(x1); y1 = std::ceil(y1);
        if (x1 <= x0 || y1 <= y0) return;   // nothing is inside the clip: every bit stays clear
        t.clipBox = RECT{ (LONG)x0, (LONG)y0, (LONG)x1, (LONG)y1 };
        t.hasClipBox = true;
        drawQuadDevice(x0, y0, x1, y1, d_.psColor, d_.blendNone, d_.clipSet, 0x80);
        for (const Clip& c : state_.clips) {
            std::vector<Gdiplus::PointF> tri;
            Gdiplus::RectF box;
            std::unique_ptr<Gdiplus::GraphicsPath> p(c.path->Clone());
            if (fans(*p, tri, box)) {   // counted only where the bit is set, so nothing is left outside the box
                Gdiplus::FillMode fm = c.path->GetFillMode();
                drawPos(tri, d_.psColor, d_.blendNone, fm == Gdiplus::FillModeAlternate ? d_.windEvenOdd : d_.windNonZero, 0x80);
            }
            drawQuadDevice(x0, y0, x1, y1, d_.psColor, d_.blendNone, c.mode == Gdiplus::CombineModeExclude ? d_.clipCutInside : d_.clipCut, 0);
            drawQuadDevice(x0, y0, x1, y1, d_.psColor, d_.blendNone, d_.clearCount, 0);
        }
    }

    // MARK: Filling

    /// Fills a path already in frame pixels with a brush: a solid color straight; anything else (gradients) painted by
    /// GDI+ into a picture of the path's box, then laid on through the same stencil.
    void fillDevice(Gdiplus::GraphicsPath& path, const Gdiplus::Brush* brush) {
        std::vector<Gdiplus::PointF> tri;
        Gdiplus::RectF box;
        const Gdiplus::FillMode fm = path.GetFillMode();
        if (!fans(path, tri, box)) return;
        applyClip();
        drawPos(tri, d_.psColor, d_.blendNone, fm == Gdiplus::FillModeAlternate ? d_.windEvenOdd : d_.windNonZero, 0x80);
        const float x0 = std::floor(box.X) - 1, y0 = std::floor(box.Y) - 1, x1 = std::ceil(box.GetRight()) + 1, y1 = std::ceil(box.GetBottom()) + 1;
        if (brush->GetType() == Gdiplus::BrushTypeSolidColor) {
            Gdiplus::Color c; static_cast<const Gdiplus::SolidBrush*>(brush)->GetColor(&c);
            setColor(c, state_.alpha);
            drawQuadDevice(x0, y0, x1, y1, d_.psColor, d_.blendNormal, d_.cover, 0);
            return;
        }
        // The brush, painted by GDI+ over the box (in frame pixels, the brush's own transform kept), as a picture.
        const int bw = std::max(1, (int)(x1 - x0)), bh = std::max(1, (int)(y1 - y0));
        if (bw > 4096 || bh > 4096) { drawQuadDevice(x0, y0, x1, y1, d_.psColor, d_.blendNone, d_.clearCount, 0); return; }
        std::vector<BYTE> pixels((size_t)bw * bh * 4, 0);
        {
            Gdiplus::Bitmap bmp(bw, bh, bw * 4, PixelFormat32bppPARGB, pixels.data());
            Gdiplus::Graphics pg(&bmp);
            Gdiplus::Matrix m; get(m);
            m.Translate(-x0, -y0, Gdiplus::MatrixOrderAppend);
            pg.SetTransform(&m);
            // The box back in user units, to fill with the brush there.
            Gdiplus::Matrix inv; get(inv); inv.Invert();
            Gdiplus::PointF c[4] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };   // round the box (not crossing itself)
            inv.TransformPoints(c, 4);
            Gdiplus::GraphicsPath area; area.AddPolygon(c, 4);
            pg.FillPath(brush, &area);
            if (onBrushPicture) onBrushPicture(bmp, x0, y0);
        }
        Tex& t = uploadTexture(brush, bw, bh, pixels.data(), (UINT)bw * 4);
        std::vector<PointF4> v = { { x0, y0, 0, 0 }, { x1, y0, 1, 0 }, { x0, y1, 0, 1 }, { x1, y0, 1, 0 }, { x1, y1, 1, 1 }, { x0, y1, 0, 1 } };
        float px[16] = { state_.alpha };
        d_.ctx->UpdateSubresource(d_.pixel, 0, nullptr, px, 0, 0);
        draw(v, d_.psImage, t.srv, d_.nearest, d_.blendNormal, d_.cover, 0);
    }

    // MARK: Pictures

    /// A texture for `key` of w × h, with these pixels (made or grown as needed).
    Tex& uploadTexture(const void*, int w, int h, const void* pixels, UINT stride) {
        const long long key = (long long)w << 32 | (unsigned)h;
        if (textures_.size() > 64 && !textures_.count(key)) { for (auto& kv : textures_) kv.second.release(); textures_.clear(); }
        Tex& t = textures_[key];
        if (t.w != w || t.h != h) {
            t.release();
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            d_.dev->CreateTexture2D(&td, nullptr, &t.t);
            d_.dev->CreateShaderResourceView(t.t, nullptr, &t.srv);
            t.w = w; t.h = h;
        }
        d_.ctx->UpdateSubresource(t.t, 0, nullptr, pixels, stride, 0);
        return t;
    }

    void drawTextured(ID3D11ShaderResourceView* srv, const std::vector<PointF4>& v, bool smoothSampling) {
        applyClip();
        float px[16] = { state_.alpha };
        d_.ctx->UpdateSubresource(d_.pixel, 0, nullptr, px, 0, 0);
        draw(v, d_.psImage, srv, smoothSampling ? d_.smooth : d_.nearest, d_.blendNormal, d_.inClip, 0x80);
    }

    /// Corners in user units (transformed here) or frame pixels (`devicePixels`), as top-left, top-right, bottom-left,
    /// bottom-right.
    void drawTextureQuad(ID3D11ShaderResourceView* srv, PointF4 c[4], bool userUnits, bool smoothSampling) {
        if (userUnits) {
            Gdiplus::Matrix m; get(m);
            Gdiplus::REAL e[6]; m.GetElements(e);
            for (int i = 0; i < 4; ++i) { const float x = c[i].x, y = c[i].y; c[i].x = e[0] * x + e[2] * y + e[4]; c[i].y = e[1] * x + e[3] * y + e[5]; }
        }
        std::vector<PointF4> v = { c[0], c[1], c[2], c[1], c[3], c[2] };
        drawTextured(srv, v, smoothSampling);
    }

    Gdiplus::Status drawText(const WCHAR* s, INT len, const Gdiplus::Font* font, const Gdiplus::RectF& r, const Gdiplus::StringFormat* f,
                             const Gdiplus::Brush* b, bool atPoint) {
        // A picture of the text at this scale (from the transform), drawn by GDI+ with the same font and brush.
        Gdiplus::Matrix m; get(m);
        Gdiplus::REAL e[6]; m.GetElements(e);
        const float scale = std::max(0.25f, std::sqrt(e[0] * e[0] + e[1] * e[1]));
        const int pad = 2;
        const int pw = std::max(1, (int)std::ceil(r.Width * scale) + 2 * pad), ph = std::max(1, (int)std::ceil(r.Height * scale) + 2 * pad);
        if (pw > 4096 || ph > 4096) return Gdiplus::Ok;
        std::vector<BYTE> pixels((size_t)pw * ph * 4, 0);
        {
            Gdiplus::Bitmap bmp(pw, ph, pw * 4, PixelFormat32bppPARGB, pixels.data());
            Gdiplus::Graphics pg(&bmp);
            pg.SetTextRenderingHint(text_);
            pg.TranslateTransform((float)pad, (float)pad);
            pg.ScaleTransform(scale, scale);
            pg.TranslateTransform(-r.X, -r.Y);
            if (atPoint) pg.DrawString(s, len, font, Gdiplus::PointF(r.X, r.Y), b);
            else pg.DrawString(s, len, font, r, f, b);
        }
        Tex& t = uploadTexture(s, pw, ph, pixels.data(), (UINT)pw * 4);
        const float p = pad / scale;
        PointF4 c[4] = { { r.X - p, r.Y - p, 0, 0 }, { r.X - p + pw / scale, r.Y - p, 1, 0 },
                         { r.X - p, r.Y - p + ph / scale, 0, 1 }, { r.X - p + pw / scale, r.Y - p + ph / scale, 1, 1 } };
        drawTextureQuad(t.srv, c, true, true);
        return Gdiplus::Ok;
    }
};
