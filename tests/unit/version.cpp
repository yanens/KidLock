// Verifies that every shipped executable carries the one CMake-generated version and
// that the build's package metadata agrees with it.
#include <windows.h>
#include "kidlock_version.h"
#include "../../src/common/protocol/protocol.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
namespace {
bool FileVersion(const wchar_t* path,unsigned& major,unsigned& minor,unsigned& patch,std::wstring& product) {
    DWORD ignored=0;
    const DWORD size=GetFileVersionInfoSizeW(path,&ignored);
    if (!size) return false;
    std::vector<unsigned char> data(size);
    if (!GetFileVersionInfoW(path,0,size,data.data())) return false;
    VS_FIXEDFILEINFO* fixed=nullptr; UINT length=0;
    if (!VerQueryValueW(data.data(),L"\\",reinterpret_cast<void**>(&fixed),&length) || !fixed) return false;
    major=HIWORD(fixed->dwFileVersionMS); minor=LOWORD(fixed->dwFileVersionMS); patch=HIWORD(fixed->dwFileVersionLS);
    wchar_t* text=nullptr;
    if (!VerQueryValueW(data.data(),L"\\StringFileInfo\\040904b0\\ProductVersion",reinterpret_cast<void**>(&text),&length) || !text)
        return false;
    product=text; return true;
}
}
int wmain(int argc,wchar_t** argv) {
    int failures=0;
    auto check=[&](bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } };
    if (argc!=4) { std::cerr<<"usage: version-tests APP HOST BUILD_VERSION\n"; return 2; }
    for (int i=1;i<=2;++i) {
        unsigned major=0,minor=0,patch=0; std::wstring product;
        check(FileVersion(argv[i],major,minor,patch,product),"version resource present");
        check(major==kidlock::versionMajor && minor==kidlock::versionMinor && patch==kidlock::versionPatch,
            "numeric file version matches CMake");
        check(product==kidlock::displayVersion,"product version matches CMake label");
    }
    std::ifstream build(argv[3]);
    std::stringstream text; text<<build.rdbuf();
    check(text.str().find("version=" KIDLOCK_VERSION_TEXT "\n")!=std::string::npos,"BUILD_VERSION version");
    check(text.str().find("package=" KIDLOCK_PACKAGE_NAME "\n")!=std::string::npos,"BUILD_VERSION package name");
    check(kidlock::protocolVersion!=0,"protocol version is independent and non-zero");
    if (failures) std::cerr<<failures<<" version checks failed\n";
    return failures?1:0;
}
