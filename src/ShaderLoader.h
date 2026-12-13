#pragma once
// All editable shaders live under src/Shaders. Their runtime copies live next
// to Dogfight.exe in shaders/, independent of the process working directory.
#include <windows.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace dogshaders {
inline std::filesystem::path RuntimePath(const wchar_t* name) {
    wchar_t modulePath[MAX_PATH]{};
    const DWORD len=GetModuleFileNameW(nullptr,modulePath,MAX_PATH);
    if(len==0||len>=MAX_PATH)
        throw std::runtime_error("DOGFIGHT: cannot locate executable for shaders");
    return std::filesystem::path(modulePath).parent_path()/L"shaders"/name;
}
inline Microsoft::WRL::ComPtr<ID3DBlob> Compile(
        const wchar_t* name,const char* entry,const char* profile,
        UINT flags=D3DCOMPILE_OPTIMIZATION_LEVEL3) {
    const auto path=RuntimePath(name);
    Microsoft::WRL::ComPtr<ID3DBlob> compiled,errors;
    const HRESULT hr=D3DCompileFromFile(path.c_str(),nullptr,
        D3D_COMPILE_STANDARD_FILE_INCLUDE,entry,profile,flags,0,
        &compiled,&errors);
    if(FAILED(hr)) {
        if(errors)
            std::cerr<<"[Shader] "<<path.string()<<": "
                     <<std::string(static_cast<const char*>(errors->GetBufferPointer()),
                                    errors->GetBufferSize())<<"\n";
        throw std::runtime_error("DOGFIGHT shader compilation failed: "+path.string()+
                                 " (HRESULT "+std::to_string(static_cast<unsigned long>(hr))+")");
    }
    return compiled;
}
}
