#include "main.cpp"
#define assert(x) do { if(!(x)){printf("failed line %d\n",__LINE__);return 1;} } while(0)
bool aboutVerified=false;
void CALLBACK inspectAbout(HWND owner,UINT,UINT_PTR timer,DWORD){
    KillTimer(owner,timer);
    HWND dialog=GetLastActivePopup(owner);
    if(dialog==owner) return;
    wchar_t text[512]{};
    for(HWND child=GetWindow(dialog,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        GetWindowText(child,text,512);
        if(wcsstr(text,VERSION_TEXT) && wcsstr(text,AUTHOR) && wcsstr(text,EMAIL))
            aboutVerified=true;
    }
    PostMessage(dialog,WM_CLOSE,0,0);
}
int main(){
    HWND w=createApp(GetModuleHandle(nullptr));
    assert(w && edit);
    SetWindowText(edit,L"单价=2\r\n单价*5\r\n1/0\r\n3");
    assert(rows.size()==4 && rows[1]==L"10" && rows[2]==L"除数为零" && rows[3]==L"3");
    SendMessage(w,WM_COMMAND,Fixed2,0);
    assert(rows[1]==L"10.00");
    SendMessage(edit,EM_SETSEL,3,4);
    SendMessage(edit,EM_REPLACESEL,TRUE,(LPARAM)L"4");
    assert(rows[1]==L"20.00");
    SendMessage(edit,WM_UNDO,0,0);
    assert(rows[1]==L"10.00");
    SendMessage(edit,EM_REDO,0,0);
    assert(rows[1]==L"20.00");
    assert(lineY(1)>lineY(0));
    auto path=L"Software\\LightCalcSmoke"+std::to_wstring(GetCurrentProcessId());
    key=path.c_str();
    HKEY test;
    DWORD created=0;
    assert(!RegCreateKeyEx(HKEY_CURRENT_USER,key,0,nullptr,0,KEY_ALL_ACCESS,nullptr,&test,&created));
    assert(created==REG_CREATED_NEW_KEY);
    save(w);
    SetWindowText(edit,L"");
    restore(w);
    assert(rows.size()==4 && rows[1]==L"20.00");
    SendMessage(w,WM_COMMAND,Remember,0);
    assert(RegQueryValueEx(test,L"Text",nullptr,nullptr,nullptr,nullptr)==ERROR_FILE_NOT_FOUND);
    RegCloseKey(test);
    RegDeleteKey(HKEY_CURRENT_USER,key);
    wstring many;
    for(int i=0;i<200;++i) many+=std::to_wstring(i)+L"\r\n";
    SetWindowText(edit,many.c_str());
    assert(rows.size()==201 && rows[199]==L"199.00");
    SendMessage(edit,EM_LINESCROLL,0,70);
    int first=int(SendMessage(edit,EM_GETFIRSTVISIBLELINE,0,0));
    assert(first>0 && lineY(first)<top()+px(25));
    assert(GetClassLongPtr(w,GCLP_HICON));
    assert(GetMenuState(GetMenu(w),About,MF_BYCOMMAND)!=UINT(-1));
    assert(SetTimer(w,1,150,inspectAbout));
    SendMessage(w,WM_COMMAND,About,0);
    assert(aboutVerified);
    DestroyWindow(w);
    puts("UI smoke passed");
}
