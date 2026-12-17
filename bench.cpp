#define UNICODE
#include <windows.h>
#include <psapi.h>
#include <cstdio>
#include <algorithm>
#include <chrono>
using Clock=std::chrono::steady_clock;
BOOL CALLBACK findApp(HWND w,LPARAM param){
    wchar_t name[80]{};
    GetClassName(w,name,80);
    if(wcscmp(name,L"LightCalcDesktop")) return TRUE;
    *reinterpret_cast<HWND*>(param)=w;
    return FALSE;
}
int main(){
    double ms[11]{};
    for(double& t:ms){
        STARTUPINFO si{sizeof(si)};
        si.dwFlags=STARTF_USESHOWWINDOW;
        si.wShowWindow=SW_HIDE;
        PROCESS_INFORMATION pi{};
        auto start=Clock::now();
        if(!CreateProcess(L".\\LightCalc.exe",nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi)) return 1;
        if(WaitForInputIdle(pi.hProcess,5000)) return 2;
        HWND w=nullptr;
        EnumThreadWindows(pi.dwThreadId,findApp,LPARAM(&w));
        HWND child=GetWindow(w,GW_CHILD);
        if(!child || !SendMessageTimeout(child,WM_NULL,0,0,SMTO_ABORTIFHUNG,1000,nullptr)) return 3;
        t=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        Sleep(500); PROCESS_MEMORY_COUNTERS_EX pm{};
        GetProcessMemoryInfo(pi.hProcess,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pm),sizeof(pm));
        printf("%.2f ms, WS %lu KiB, private %lu KiB\n",t,pm.WorkingSetSize/1024,pm.PrivateUsage/1024);
        PostThreadMessage(pi.dwThreadId,WM_QUIT,0,0);
        if(WaitForSingleObject(pi.hProcess,3000)) return 4;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    std::sort(ms+1,ms+11);
    printf("median %.2f ms\n",(ms[5]+ms[6])/2);
}
