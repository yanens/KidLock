#pragma once
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <stdexcept>

namespace kidlock {
inline void SnapshotWindow(HWND window,const std::filesystem::path& path) {
    using Microsoft::WRL::ComPtr;
    RECT rect{}; GetClientRect(window,&rect);
    const int width=rect.right,height=rect.bottom;
    if (width<1 || height<1) throw std::runtime_error("Snapshot bounds unavailable.");
    HDC screen=GetDC(window);
    if (!screen) throw std::runtime_error("Snapshot device context unavailable.");
    HDC memory=CreateCompatibleDC(screen);
    BITMAPINFO bitmap{}; bitmap.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bitmap.bmiHeader.biWidth=width; bitmap.bmiHeader.biHeight=-height;
    bitmap.bmiHeader.biPlanes=1; bitmap.bmiHeader.biBitCount=32; bitmap.bmiHeader.biCompression=BI_RGB;
    void* bits=nullptr;
    HBITMAP image=CreateDIBSection(screen,&bitmap,DIB_RGB_COLORS,&bits,nullptr,0);
    ReleaseDC(window,screen);
    if (!memory || !image) {
        if (memory) DeleteDC(memory); if (image) DeleteObject(image);
        throw std::runtime_error("Snapshot bitmap unavailable.");
    }
    auto previous=SelectObject(memory,image);
        SendMessageW(window,WM_ERASEBKGND,reinterpret_cast<WPARAM>(memory),0);
    SendMessageW(window,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(memory),PRF_CLIENT);
    for (HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
        if (!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)) continue;
        RECT childRect{}; GetWindowRect(child,&childRect);
        MapWindowPoints(HWND_DESKTOP,window,reinterpret_cast<POINT*>(&childRect),2);
        const int saved=SaveDC(memory);
        SetViewportOrgEx(memory,childRect.left,childRect.top,nullptr);
        IntersectClipRect(memory,0,0,childRect.right-childRect.left,childRect.bottom-childRect.top);
        SendMessageW(child,WM_PRINT,reinterpret_cast<WPARAM>(memory),
            PRF_CLIENT|PRF_NONCLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
        wchar_t className[32]{}; GetClassNameW(child,className,32);
        if (_wcsicmp(className,L"COMBOBOX")==0 &&
            (GetWindowLongPtrW(child,GWL_STYLE)&CBS_OWNERDRAWFIXED)) {
            const auto selected=SendMessageW(child,CB_GETCURSEL,0,0);
            if (selected<0) {
                RestoreDC(memory,saved); SelectObject(memory,previous); DeleteDC(memory); DeleteObject(image);
                throw std::runtime_error("Snapshot combo has no selection.");
            }
            DRAWITEMSTRUCT draw{}; draw.CtlType=ODT_COMBOBOX;
            draw.CtlID=static_cast<UINT>(GetDlgCtrlID(child)); draw.itemID=static_cast<UINT>(selected);
            draw.itemAction=ODA_DRAWENTIRE; draw.itemState=ODS_COMBOBOXEDIT;
            if (!IsWindowEnabled(child)) draw.itemState|=ODS_DISABLED;
            draw.hwndItem=child; draw.hDC=memory;
            draw.rcItem={2,2,childRect.right-childRect.left-
                GetSystemMetricsForDpi(SM_CXVSCROLL,GetDpiForWindow(child))-2,childRect.bottom-childRect.top-2};
            SendMessageW(window,WM_DRAWITEM,draw.CtlID,reinterpret_cast<LPARAM>(&draw));
        }
        RestoreDC(memory,saved);
    }
    bool captured=false;
    const auto* pixels=static_cast<const unsigned char*>(bits);
    for (size_t i=0;i<static_cast<size_t>(width)*static_cast<size_t>(height)*4;i+=4)
        if (pixels[i] || pixels[i+1] || pixels[i+2]) { captured=true; break; }
    SelectObject(memory,previous);
    DeleteDC(memory);
    if (!captured) { DeleteObject(image); throw std::runtime_error("Offscreen window rendering failed."); }
    struct BitmapCleanup { HBITMAP image; ~BitmapCleanup() { DeleteObject(image); } } cleanup{image};
    const HRESULT initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if (FAILED(initialized)) throw std::runtime_error("Snapshot COM initialization failed.");
    struct ComCleanup { ~ComCleanup() { CoUninitialize(); } } com;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmap> source;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> properties;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateBitmapFromHBITMAP(image,nullptr,WICBitmapIgnoreAlpha,&source)) ||
        FAILED(factory->CreateStream(&stream)))
        throw std::runtime_error("Snapshot image resources unavailable.");
    std::filesystem::create_directories(path.parent_path());
    if (FAILED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) ||
        FAILED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame,&properties)) ||
        FAILED(frame->Initialize(properties.Get())) ||
        FAILED(frame->SetSize(static_cast<UINT>(width),static_cast<UINT>(height))))
        throw std::runtime_error("Snapshot PNG initialization failed.");
    WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGR;
    if (FAILED(frame->SetPixelFormat(&format)) || FAILED(frame->WriteSource(source.Get(),nullptr)) ||
        FAILED(frame->Commit()) || FAILED(encoder->Commit()))
        throw std::runtime_error("Snapshot PNG encoding failed.");
}
}