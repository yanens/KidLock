// Development tool: generates the original KidLock application icon (a soft teal shield with
// a rounded cream padlock). Frames 16-128 are 32-bit BMP for the widest shell compatibility;
// the 256 frame is PNG-compressed through WIC to keep the executables small.
#include <windows.h>
#include <wincodec.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")
namespace {
using Bytes=std::vector<unsigned char>;
void U16(Bytes& out,uint16_t v) { out.push_back(static_cast<unsigned char>(v)); out.push_back(static_cast<unsigned char>(v>>8)); }
void U32(Bytes& out,uint32_t v) { U16(out,static_cast<uint16_t>(v)); U16(out,static_cast<uint16_t>(v>>16)); }
// Coordinates are normalised, y grows downwards.
bool Shield(double x,double y) {
    const double u=std::abs((x-0.5)/0.38),v=(y-0.08)/0.84;
    if (v<0 || v>1) return false;
    if (v<0.12) return u<=0.8+0.2*std::sqrt(std::max(0.0,1-std::pow((v-0.12)/0.12,2)));
    return u<=(v<0.58?1:std::sqrt(std::max(0.0,(1-v)/0.42)));
}
double RoundRect(double x,double y,double l,double t,double r,double b,double radius) {
    const double dx=std::max({l+radius-x,0.0,x-(r-radius)}),dy=std::max({t+radius-y,0.0,y-(b-radius)});
    return std::sqrt(dx*dx+dy*dy)-radius;   // <=0 inside
}
bool Body(double x,double y) { return RoundRect(x,y,0.31,0.44,0.69,0.71,0.05)<=0; }
bool Shackle(double x,double y) {
    const double dx=x-0.5,dy=y-0.40,d=std::sqrt(dx*dx+dy*dy);
    return (y<=0.40 && d>=0.085 && d<=0.135) || (y>0.40 && y<0.46 && std::abs(dx)>=0.085 && std::abs(dx)<=0.135);
}
bool Keyhole(double x,double y) {
    const double dx=x-0.5,dy=y-0.555;
    return dx*dx+dy*dy<=0.034*0.034 || (std::abs(dx)<=0.014 && y>=0.555 && y<=0.64);
}
struct Pixel { double r=0,g=0,b=0,a=0; };
Pixel Sample(double x,double y,bool keyhole) {
    if (!Shield(x,y)) return {};
    // Vertical gradient, lighter at the top, with a thin lighter rim for definition.
    const double t=std::clamp((y-0.08)/0.84,0.0,1.0);
    double r=84-34*t,g=176-52*t,b=170-44*t;
    const bool rim=!Shield(x-0.022,y) || !Shield(x+0.022,y) || !Shield(x,y-0.022) || !Shield(x,y+0.022);
    if (rim) { r+=26; g+=24; b+=22; }
    if (Body(x,y) || Shackle(x,y)) {
        if (keyhole && Body(x,y) && Keyhole(x,y)) { r=44; g=112; b=118; }
        else { r=255; g=248; b=232; }
    }
    return {r,g,b,1};
}
// Premultiplied BGRA pixels, top-down, 6x6 supersampled.
std::vector<unsigned char> Render(unsigned size) {
    std::vector<unsigned char> pixels(static_cast<size_t>(size)*size*4);
    const unsigned grid=6;
    const bool keyhole=size>=32;
    for (unsigned yy=0;yy<size;++yy) for (unsigned xx=0;xx<size;++xx) {
        Pixel sum;
        for (unsigned sy=0;sy<grid;++sy) for (unsigned sx=0;sx<grid;++sx) {
            const auto s=Sample((xx+(sx+0.5)/grid)/size,(yy+(sy+0.5)/grid)/size,keyhole);
            sum.r+=s.r*s.a; sum.g+=s.g*s.a; sum.b+=s.b*s.a; sum.a+=s.a;
        }
        const double n=grid*grid;
        auto* p=&pixels[(static_cast<size_t>(yy)*size+xx)*4];
        p[0]=static_cast<unsigned char>(std::lround(sum.b/n)); p[1]=static_cast<unsigned char>(std::lround(sum.g/n));
        p[2]=static_cast<unsigned char>(std::lround(sum.r/n)); p[3]=static_cast<unsigned char>(std::lround(sum.a/n*255));
        if (p[3]) for (int c=0;c<3;++c) p[c]=static_cast<unsigned char>(std::min(255,p[c]*255/p[3]));
    }
    return pixels;   // straight (unpremultiplied) BGRA after the division above
}
Bytes Bitmap(unsigned size,const std::vector<unsigned char>& pixels) {
    Bytes out;
    U32(out,40); U32(out,size); U32(out,size*2); U16(out,1); U16(out,32);
    U32(out,0); U32(out,size*size*4); U32(out,0); U32(out,0); U32(out,0); U32(out,0);
    for (unsigned row=0;row<size;++row) {
        const auto* line=&pixels[static_cast<size_t>(size-1-row)*size*4];
        out.insert(out.end(),line,line+size*4);
    }
    const unsigned stride=((size+31)/32)*4;
    for (unsigned row=0;row<size;++row) for (unsigned x=0;x<stride;++x) {
        unsigned char mask=0;
        for (unsigned bit=0;bit<8;++bit) {
            const unsigned px=x*8+bit;
            if (px>=size || pixels[(static_cast<size_t>(size-1-row)*size+px)*4+3]==0) mask|=static_cast<unsigned char>(0x80u>>bit);
        }
        out.push_back(mask);
    }
    return out;
}
template<class T> struct Com {
    T* p=nullptr;
    ~Com() { if (p) p->Release(); }
    T** put() { return &p; }
    T* operator->() const { return p; }
};
void Check(HRESULT hr,const char* what) { if (FAILED(hr)) throw std::runtime_error(what); }
Bytes Png(unsigned size,const std::vector<unsigned char>& pixels) {
    Com<IWICImagingFactory> factory;
    Check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put())),"WIC factory");
    Com<IStream> stream; Check(CreateStreamOnHGlobal(nullptr,TRUE,stream.put()),"stream");
    Com<IWICBitmapEncoder> encoder; Check(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,encoder.put()),"encoder");
    Check(encoder->Initialize(stream.p,WICBitmapEncoderNoCache),"encoder init");
    Com<IWICBitmapFrameEncode> frame; Check(encoder->CreateNewFrame(frame.put(),nullptr),"frame");
    Check(frame->Initialize(nullptr),"frame init"); Check(frame->SetSize(size,size),"size");
    WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA; Check(frame->SetPixelFormat(&format),"format");
    if (format!=GUID_WICPixelFormat32bppBGRA) throw std::runtime_error("PNG pixel format");
    Check(frame->WritePixels(size,size*4,static_cast<UINT>(pixels.size()),const_cast<BYTE*>(pixels.data())),"pixels");
    Check(frame->Commit(),"frame commit"); Check(encoder->Commit(),"encoder commit");
    HGLOBAL global=nullptr; Check(GetHGlobalFromStream(stream.p,&global),"global");
    STATSTG stat{}; Check(stream->Stat(&stat,STATFLAG_NONAME),"stat");
    const auto* data=static_cast<const unsigned char*>(GlobalLock(global));
    if (!data) throw std::runtime_error("lock");
    Bytes out(data,data+stat.cbSize.QuadPart); GlobalUnlock(global);
    return out;
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if (argc!=2) throw std::runtime_error("Usage: KidLock.IconGen OUTPUT.ico");
        const std::filesystem::path path=argv[1];
        if (std::filesystem::exists(path)) throw std::runtime_error("Refusing icon overwrite.");
        Check(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"COM");
        struct ComScope { ~ComScope() { CoUninitialize(); } } scope;
        constexpr std::array<unsigned,9> sizes{16,20,24,32,40,48,64,128,256};
        std::vector<Bytes> images;
        for (auto size:sizes) {
            const auto pixels=Render(size);
            images.push_back(size>=256?Png(size,pixels):Bitmap(size,pixels));
        }
        Bytes file; U16(file,0); U16(file,1); U16(file,static_cast<uint16_t>(sizes.size()));
        uint32_t offset=6+16*static_cast<uint32_t>(sizes.size());
        for (size_t i=0;i<sizes.size();++i) {
            file.push_back(static_cast<unsigned char>(sizes[i])); file.push_back(static_cast<unsigned char>(sizes[i]));
            file.push_back(0); file.push_back(0); U16(file,1); U16(file,32);
            U32(file,static_cast<uint32_t>(images[i].size())); U32(file,offset);
            offset+=static_cast<uint32_t>(images[i].size());
        }
        for (const auto& image:images) file.insert(file.end(),image.begin(),image.end());
        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path,std::ios::binary);
        output.write(reinterpret_cast<const char*>(file.data()),static_cast<std::streamsize>(file.size()));
        if (!output) throw std::runtime_error("Icon write failed.");
        std::wcout<<L"Created original shield ICO: "<<path.wstring()<<L"\n"; return 0;
    } catch (const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
}
