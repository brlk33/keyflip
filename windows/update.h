#pragma once
#include <winhttp.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <cwchar>
#include <string>
#include <vector>
#include <array>
#include <atomic>
#include <iterator>
#include <algorithm>
#include <string_view>
#include <cstdint>
#include "../update/public.h"
#ifdef _MSC_VER
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"bcrypt.lib")
#endif

namespace kfupdate {
inline constexpr wchar_t version[]=L"1.0.16";
constexpr wchar_t host[]=L"github.com";
constexpr wchar_t release[]=L"/brlk33/keyflip/releases/";
constexpr wchar_t uninstall[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\keyflip";
constexpr wchar_t settings[]=L"Software\\KeyFlip";
constexpr UINT ready=WM_APP+20;
inline std::atomic<DWORD> pending{0};
constexpr size_t limit=25u*1024u*1024u;
using Bytes=std::vector<unsigned char>;

struct Net {HINTERNET value=nullptr; ~Net(){if(value)WinHttpCloseHandle(value);}};
struct Process {HANDLE value=nullptr; ~Process(){if(value)CloseHandle(value);}};
inline Bytes get(const std::wstring &path,size_t maximum) {
    Net session{WinHttpOpen(L"KeyFlip/1.0",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,nullptr,nullptr,0)};
    if(!session.value)return {};
    WinHttpSetTimeouts(session.value,8000,8000,8000,12000);
    DWORD redirects=5,policy=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if(!WinHttpSetOption(session.value,WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS,&redirects,sizeof(redirects))||
       !WinHttpSetOption(session.value,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy)))return {};
    Net connection{WinHttpConnect(session.value,host,INTERNET_DEFAULT_HTTPS_PORT,0)};
    if(!connection.value)return {};
    Net request{WinHttpOpenRequest(connection.value,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
    if(!request.value||!WinHttpSendRequest(request.value,WINHTTP_NO_ADDITIONAL_HEADERS,0,nullptr,0,0,0)||
       !WinHttpReceiveResponse(request.value,nullptr))return {};
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX)
       ||status!=200)return {};
    Bytes result;
    std::array<unsigned char,8192> chunk{};
    const auto started=GetTickCount64();
    for(;;){
        DWORD n=0;
        if(!WinHttpReadData(request.value,chunk.data(),DWORD(chunk.size()),&n))return {};
        if(!n)return result;
        if(n>maximum-result.size()||GetTickCount64()-started>60000)return {};
        result.insert(result.end(),chunk.begin(),chunk.begin()+n);
    }
}
inline Bytes sha256(const Bytes &src){
    if(src.empty())return {};
    BCRYPT_ALG_HANDLE alg=nullptr;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0))return {};
    Bytes out(32);
    if(BCryptHash(alg,nullptr,0,const_cast<PUCHAR>(src.data()),ULONG(src.size()),out.data(),ULONG(out.size())))out.clear();
    BCryptCloseAlgorithmProvider(alg,0);
    return out;
}
inline bool verify(const Bytes &manifest,const Bytes &sig){
    auto hash=sha256(manifest);
    if(hash.size()!=32||sig.size()!=sizeof(releaseModulus))return false;
    BCRYPT_RSAKEY_BLOB header{BCRYPT_RSAPUBLIC_MAGIC,2048,3,ULONG(sizeof(releaseModulus)),0,0};
    Bytes blob(reinterpret_cast<unsigned char*>(&header),reinterpret_cast<unsigned char*>(&header)+sizeof(header));
    blob.insert(blob.end(),{1,0,1});
    blob.insert(blob.end(),std::begin(releaseModulus),std::end(releaseModulus));
    BCRYPT_ALG_HANDLE alg=nullptr;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_RSA_ALGORITHM,nullptr,0))return false;
    BCRYPT_KEY_HANDLE key=nullptr;
    bool ok=false;
    if(!BCryptImportKeyPair(alg,nullptr,BCRYPT_RSAPUBLIC_BLOB,&key,blob.data(),ULONG(blob.size()),0)){
        BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
        ok=!BCryptVerifySignature(key,&padding,hash.data(),ULONG(hash.size()),const_cast<PUCHAR>(sig.data()),ULONG(sig.size()),BCRYPT_PAD_PKCS1);
        BCryptDestroyKey(key);
    }
    BCryptCloseAlgorithmProvider(alg,0);
    return ok;
}
inline int64_t ver(std::string_view s){
    int64_t total=0;
    for(int part=0;part<3;part++){
        const auto n=part==2?s.size():s.find('.');
        if(n==0||n>6)return -1;
        int64_t val=0;
        for(char c:s.substr(0,n)){if(c<'0'||c>'9')return -1;val=val*10+c-'0';}
        total=total*1000000+val;
        if(part!=2)s.remove_prefix(n+1);
    }
    return total;
}
inline std::string hex(const Bytes &b){
    std::string s;const char digits[]="0123456789abcdef";
    for(unsigned char c:b){s+=digits[c>>4];s+=digits[c&15];}
    return s;
}
struct Release {std::wstring v;std::string hash;};
inline Release parse(const Bytes &meta,const Bytes &sig){
    if(meta.size()>512||!verify(meta,sig))return {};
    const std::string s(meta.begin(),meta.end());
    const auto n=s.find('\n');
    if(n==s.npos||n<5||n>20||s.size()!=n+131||s[n+65]!='\n'||s.back()!='\n')return {};
    const auto name=s.substr(0,n);
    const auto hash=s.substr(n+66,64);
    const std::wstring own(version);
    if(ver(name)<=ver(std::string(own.begin(),own.end()))||
       !std::all_of(s.begin()+n+1,s.begin()+n+65,[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');})||
       !std::all_of(hash.begin(),hash.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}))return {};
    return {std::wstring(name.begin(),name.end()),hash};
}
inline bool selfTest(){
    constexpr std::string_view probe="KeyFlip release signature test v1\n";
    Bytes data(probe.begin(),probe.end()),signature{
 0xda,0x5b,0x15,0x29,0x00,0xfa,0xa0,0xf4,0x2a,0x68,0xb6,0x6f,0x99,0x90,0xa9,0x29,
 0x5b,0x46,0xe5,0xbd,0x02,0x48,0xd6,0xf8,0x8d,0x10,0x58,0x62,0xbe,0x6a,0x40,0x87,
 0x40,0xed,0xf0,0x1f,0xe1,0x53,0xdc,0xb7,0x44,0x4a,0x30,0x14,0xba,0x83,0x4b,0xd9,
 0x25,0xc7,0x72,0xf9,0xe9,0x2b,0x9b,0x02,0xcf,0x09,0x2e,0xe2,0x40,0xcd,0x82,0x04,
 0xc1,0x28,0x25,0x78,0x41,0x1d,0x2d,0x63,0x18,0xab,0xb5,0x7d,0x89,0xcd,0xd7,0x64,
 0xc7,0x71,0x0a,0xa4,0x81,0xd3,0x5f,0x62,0x9c,0x5e,0xf8,0x1f,0x65,0xe1,0x4d,0xa0,
 0x38,0x5e,0xf8,0x08,0xf9,0x5d,0x7a,0x1b,0xde,0x17,0x25,0xf6,0xf4,0xde,0x87,0xb2,
 0xcf,0x59,0xcd,0x25,0x2d,0x35,0xd8,0x14,0xa3,0x49,0x4a,0x24,0x81,0x52,0x43,0x75,
 0xad,0x0a,0xc3,0xcb,0xfd,0xaa,0xeb,0x45,0x14,0x82,0xeb,0x75,0x20,0x15,0x31,0x31,
 0x92,0x37,0x07,0x15,0x52,0x31,0xe1,0xc4,0x48,0xbb,0xc8,0x37,0x34,0x38,0x12,0x23,
 0x73,0xa4,0x14,0xa0,0x2c,0x20,0x06,0xf0,0xab,0x97,0x28,0x5e,0x78,0xba,0x14,0x1f,
 0xc9,0x01,0xb5,0x10,0xf7,0x1f,0x42,0x08,0xf0,0x5e,0xcd,0xb9,0xa9,0x1e,0xae,0x97,
 0x6b,0x13,0xab,0x07,0x90,0xc6,0x6d,0x34,0x51,0x62,0xd3,0xdc,0xf1,0xfa,0xe3,0x33,
 0x75,0x02,0xb8,0xc9,0xa3,0x09,0xd6,0x77,0xff,0xc3,0x6f,0xce,0x44,0x59,0xfd,0x73,
 0x23,0x88,0xed,0x8f,0xed,0x30,0x6b,0x67,0x53,0x34,0xbd,0x58,0x0c,0xfb,0x8f,0xf5,
 0x75,0xea,0xdd,0xf8,0xf5,0xa4,0x79,0x3b,0xca,0x81,0x4e,0xec,0xde,0x1d,0x72,0x85,
    };
    if(!verify(data,signature)||ver("1.0.15")<=ver("1.0.14")||ver("1.0.14.1")!=-1)return false;
    data[0]^=1;
    return !verify(data,signature)&&parse(data,signature).v.empty();
}
inline std::wstring appPath(){
    wchar_t path[32768];
    const auto n=GetModuleFileNameW(nullptr,path,DWORD(std::size(path)));
    return n&&n<std::size(path)?std::wstring(path,n):std::wstring();
}
inline std::wstring folder(const std::wstring &p){
    const auto where=p.find_last_of(L'\\');return where==p.npos?std::wstring():p.substr(0,where);
}
inline std::wstring installed(){
    wchar_t value[32768];
    DWORD size=sizeof(value);
    if(RegGetValueW(HKEY_CURRENT_USER,uninstall,L"InstallLocation",RRF_RT_REG_SZ,nullptr,value,&size)!=ERROR_SUCCESS||!*value)return {};
    return std::wstring(value)+L"\\keyflip.exe";
}
inline bool samePath(const std::wstring &a,const std::wstring &b){return !a.empty()&&!b.empty()&&!_wcsicmp(a.c_str(),b.c_str());}
inline bool save(const std::wstring &path,const Bytes &b){
    if(b.empty())return false;
    HANDLE h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    const bool ok=WriteFile(h,b.data(),DWORD(b.size()),&written,nullptr)&&written==b.size();
    CloseHandle(h);return ok;
}
inline Bytes read(const std::wstring &path,size_t maximum){
    HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return {};
    LARGE_INTEGER size{};
    Bytes data;
    if(GetFileSizeEx(h,&size)&&size.QuadPart>0&&uint64_t(size.QuadPart)<=maximum){
        data.resize(size_t(size.QuadPart));
        DWORD n=0;
        if(!ReadFile(h,data.data(),DWORD(data.size()),&n,nullptr)||n!=data.size())data.clear();
    }
    CloseHandle(h);return data;
}
inline bool run(const std::wstring &exe,const std::wstring &args,Process &out){
    auto command=L"\""+exe+L"\" "+args;
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,folder(exe).c_str(),&si,&pi))return false;
    CloseHandle(pi.hThread);out.value=pi.hProcess;return true;
}
inline bool exitsZero(Process &p,DWORD ms){
    DWORD status=1;
    return p.value&&WaitForSingleObject(p.value,ms)==WAIT_OBJECT_0&&GetExitCodeProcess(p.value,&status)&&status==0;
}
inline std::wstring staging(){
    wchar_t base[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,base)))return {};
    Bytes random(12);
    if(BCryptGenRandom(nullptr,random.data(),ULONG(random.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG))return {};
    auto tag=hex(random);
    auto dir=std::wstring(base)+L"\\KeyFlip-update-"+std::wstring(tag.begin(),tag.end());
    return CreateDirectoryW(dir.c_str(),nullptr)?dir:std::wstring();
}
inline void cleanup(const std::wstring &dir){
    for(auto leaf:{L"update-v1.txt",L"update-v1.sig",L"keyflip-setup.exe",L"helper.exe"})
        DeleteFileW((dir+L"\\"+leaf).c_str());
    RemoveDirectoryW(dir.c_str());
}
inline bool due(){
    FILETIME ft;GetSystemTimeAsFileTime(&ft);
    const ULONGLONG now=(ULONGLONG(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
    HKEY key;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,settings,0,nullptr,0,KEY_READ|KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return false;
    ULONGLONG last=0;DWORD size=sizeof(last);
    RegGetValueW(key,nullptr,L"LastUpdateCheck",RRF_RT_REG_QWORD,nullptr,&last,&size);
    const bool allowed=(!last||last>now||now-last>=864000000000ull)&&
        RegSetValueExW(key,L"LastUpdateCheck",0,REG_QWORD,reinterpret_cast<const BYTE*>(&now),sizeof(now))==ERROR_SUCCESS;
    RegCloseKey(key);return allowed;
}
inline DWORD WINAPI check(LPVOID raw){
    const auto own=appPath();
    if(!samePath(own,installed())||!due())return 0;
    auto manifest=get(std::wstring(release)+L"latest/download/update-v1.txt",512);
    if(manifest.empty())return 0;
    auto sig=get(std::wstring(release)+L"latest/download/update-v1.sig",256);
    auto target=parse(manifest,sig);
    if(target.v.empty())return 0;
    auto binary=get(std::wstring(release)+L"download/v"+target.v+L"/keyflip-setup.exe",limit);
    if(hex(sha256(binary))!=target.hash)return 0;
    const auto dir=staging();
    if(dir.empty())return 0;
    auto helper=dir+L"\\helper.exe";
    Process child;
    if(!save(dir+L"\\update-v1.txt",manifest)||!save(dir+L"\\update-v1.sig",sig)||
       !save(dir+L"\\keyflip-setup.exe",binary)||!CopyFileW(own.c_str(),helper.c_str(),TRUE)||
       !run(helper,L"--apply-update "+std::to_wstring(GetCurrentProcessId()),child)){
        cleanup(dir);return 0;
    }
    pending.store(GetProcessId(child.value));
    (void)raw;
    return 0;
}
inline int apply(DWORD pid){
    const auto own=appPath(),dir=folder(own),old=installed();
    auto root=folder(dir);
    wchar_t base[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,base))||
       !samePath(root,base)||dir.compare(root.size(),16,L"\\KeyFlip-update-")||
       !samePath(own,dir+L"\\helper.exe")||old.empty())return 1;
    Process parent{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid)};
    wchar_t path[32768];DWORD size=DWORD(std::size(path));
    if(!parent.value||!QueryFullProcessImageNameW(parent.value,0,path,&size)||
       !samePath(std::wstring(path,size),old))return 1;
    const auto target=parse(read(dir+L"\\update-v1.txt",512),read(dir+L"\\update-v1.sig",256));
    const auto installer=dir+L"\\keyflip-setup.exe";
    if(target.v.empty())return 1;
    HWND gui=FindWindowW(L"KeyFlipWindowV1",nullptr);
    DWORD hostPid=0; if(gui)GetWindowThreadProcessId(gui,&hostPid);
    if(hostPid!=pid||!PostMessageW(gui,ready,GetCurrentProcessId(),0)||
       WaitForSingleObject(parent.value,15000)!=WAIT_OBJECT_0)return 1;
    // Keep the verified package immutable until the installer has exited.
    HANDLE lease=CreateFileW(installer.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    bool ok=false;Process setup,probe,app;
    if(lease!=INVALID_HANDLE_VALUE){
        if(!target.v.empty()&&hex(sha256(read(installer,limit)))==target.hash&&
           run(installer,L"/S /D="+folder(old),setup)){
            // Never restore over a still-running installer.
            ok=exitsZero(setup,INFINITE)&&run(old,L"--verify-version="+target.v,probe)&&exitsZero(probe,15000);
            if(!ok)CopyFileW(own.c_str(),old.c_str(),FALSE);
        }
        CloseHandle(lease);
    }
    run(old,L"--background",app);
    cleanup(dir);
    // Windows keeps a running executable locked. Remove just our helper at
    // next successful check/start, not via a persistent privileged task.
    return ok?0:1;
}
inline void removeOldHelpers(){
    wchar_t base[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,base)))return;
    std::wstring root(base);
    WIN32_FIND_DATAW f{};HANDLE search=FindFirstFileW((root+L"\\KeyFlip-update-*").c_str(),&f);
    if(search==INVALID_HANDLE_VALUE)return;
    FILETIME ft;GetSystemTimeAsFileTime(&ft);
    const auto now=(uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
    do{
        std::wstring name=f.cFileName;
        const auto time=(uint64_t(f.ftLastWriteTime.dwHighDateTime)<<32)|f.ftLastWriteTime.dwLowDateTime;
        if((f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(f.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&
           now>time&&now-time>36000000000ull&&name.size()==39&&name.find_first_not_of(L"0123456789abcdef",15)==name.npos)
            cleanup(root+L"\\"+name);
    }while(FindNextFileW(search,&f));
    FindClose(search);
}
}
