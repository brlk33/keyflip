// Use only on a disposable Windows CI runner. Includes the NSIS process,
// its code and all private committed memory, not just its LZMA dictionary.
#include <windows.h>
#include <cstdio>
#include <string>

static bool measure(const wchar_t *path, const wchar_t *args) {
    HANDLE job=CreateJobObjectW(nullptr,nullptr);
    if(!job)return false;
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    std::wstring cmd=std::wstring(L"\"")+path+L"\" "+args;
    if(!CreateProcessW(path,cmd.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED,
                       nullptr,nullptr,&startup,&process)){
        CloseHandle(job);
        return false;
    }
    bool ok=AssignProcessToJobObject(job,process.hProcess)&&
            ResumeThread(process.hThread)!=DWORD(-1)&&
            WaitForSingleObject(process.hProcess,30000)==WAIT_OBJECT_0;
    if(!ok)TerminateProcess(process.hProcess,1);
    DWORD code=1;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION memory{};
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION cpu{};
    ok=ok&&GetExitCodeProcess(process.hProcess,&code)&&code==0&&
        QueryInformationJobObject(job,JobObjectExtendedLimitInformation,&memory,sizeof(memory),nullptr)&&
        QueryInformationJobObject(job,JobObjectBasicAccountingInformation,&cpu,sizeof(cpu),nullptr);
    if(ok)wprintf(L"%ls peak_private_bytes=%zu cpu_us=%lld\n",path,
        memory.PeakProcessMemoryUsed,(cpu.TotalUserTime.QuadPart+cpu.TotalKernelTime.QuadPart)/10);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    CloseHandle(job);
    return ok;
}
int wmain(int argc,wchar_t **argv){
    if(argc!=3||!GetEnvironmentVariableW(L"GITHUB_ACTIONS",nullptr,0))return 2;
    return measure(argv[1],L"/S")&&measure(argv[2],L"--self-test")?0:1;
}
