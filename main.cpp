#define UNICODE
#define _UNICODE
#define NOMINMAX
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <richedit.h>
#include <vector>
#include <algorithm>
#include "calc.h"
#include "resource.h"

using std::wstring;
enum Command {Undo=101,Redo,SelectAll,CopyResult,Clear,Auto,Fixed2,Fixed4,Fixed6,Group,Pin,Remember,Help,About,
              Opaque,Glass15,Glass25,Glass30,Glass50};
constexpr DWORD levels[]={0,15,25,30,50};
DWORD transparency=25;
HWND backdrop;
HMENU glassMenu;
constexpr COLORREF paper=RGB(254,254,254);
HWND edit;
HFONT font;
std::vector<wstring> rows;
int digits=-1,split,scale=96;
bool group=false,pinned=true,remember=true;
constexpr int limit=65535;
const wchar_t* key=L"Software\\LightCalcDesktop";
int px(int n){return MulDiv(n,scale,96);}
int top(){return px(40);}
int left(){return px(54);}
int bottom(){return px(32);}

wstring content(){
    wstring s(GetWindowTextLength(edit)+1,0);
    s.resize(GetWindowText(edit,s.data(),int(s.size())));
    return s;
}
void refresh(HWND w){
    auto s=content();
    rows.clear();
    calc::Vars vars;
    size_t start=0;
    for(size_t i=0;i<=s.size();++i){
        if(i<s.size() && s[i]!=L'\r' && s[i]!=L'\n') continue;
        rows.push_back(calc::evaluate(s.substr(start,i-start),vars,digits,group));
        if(i+1<s.size() && s[i]==L'\r' && s[i+1]==L'\n') ++i;
        start=i+1;
    }
    InvalidateRect(w,nullptr,FALSE);
}
int current(){
    return int(SendMessage(edit,EM_LINEFROMCHAR,WPARAM(-1),0));
}
void copyRow(HWND w,int i){
    if(i<0 || i>=int(rows.size()) || rows[i].empty()) return;
    size_t size=(rows[i].size()+1)*sizeof(wchar_t);
    HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,size);
    if(!mem) return;
    if(auto data=GlobalLock(mem)){
        memcpy(data,rows[i].c_str(),size);
        GlobalUnlock(mem);
        if(OpenClipboard(w)){
            if(EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,mem)) mem=nullptr;
            CloseClipboard();
        }
    }
    if(mem) GlobalFree(mem);
}
HMENU menus(){
    HMENU bar=CreateMenu(),e=CreatePopupMenu(),s=CreatePopupMenu();
    AppendMenu(e,0,Undo,L"撤销\tCtrl+Z");
    AppendMenu(e,0,Redo,L"重做\tCtrl+Y");
    AppendMenu(e,0,SelectAll,L"全选\tCtrl+A");
    AppendMenu(e,0,CopyResult,L"复制本行结果\tCtrl+Enter");
    AppendMenu(e,0,Clear,L"清空算式");
    AppendMenu(s,0,Auto,L"自动精度");
    AppendMenu(s,0,Fixed2,L"保留 2 位小数");
    AppendMenu(s,0,Fixed4,L"保留 4 位小数");
    AppendMenu(s,0,Fixed6,L"保留 6 位小数");
    AppendMenu(s,MF_SEPARATOR,0,nullptr);
    AppendMenu(s,0,Group,L"千分位");
    AppendMenu(s,0,Pin,L"窗口置顶\tF2");
    glassMenu=CreatePopupMenu();
    AppendMenu(glassMenu,0,Opaque,L"不透明");
    AppendMenu(glassMenu,0,Glass15,L"15%");
    AppendMenu(glassMenu,0,Glass25,L"25%（默认）");
    AppendMenu(glassMenu,0,Glass30,L"30%");
    AppendMenu(glassMenu,0,Glass50,L"50%");
    AppendMenu(s,MF_POPUP,UINT_PTR(glassMenu),L"背景透明度");
    AppendMenu(s,0,Remember,L"退出时记住算式");
    AppendMenu(bar,MF_POPUP,UINT_PTR(e),L"编辑(&E)");
    AppendMenu(bar,MF_POPUP,UINT_PTR(s),L"设置(&S)");
    AppendMenu(bar,0,Help,L"用法(&H)");
    AppendMenu(bar,0,About,L"关于(&A)");
    return bar;
}
// Win7 layers top-level windows only. Keep text opaque and put a translucent
// sheet immediately below the keyed workspace, excluding the frame and menus.
void syncSheet(HWND w){
    if(!backdrop) return;
    RECT r;
    GetClientRect(w,&r);
    if(!transparency || !IsWindowVisible(w) || IsIconic(w) || r.bottom<=top()+bottom()){
        ShowWindow(backdrop,SW_HIDE);
        return;
    }
    POINT pt{0,top()};
    ClientToScreen(w,&pt);
    SetWindowPos(backdrop,w,pt.x,pt.y,r.right,r.bottom-top()-bottom(),
                 SWP_SHOWWINDOW|SWP_NOACTIVATE);
}
LRESULT CALLBACK sheetProc(HWND sheet,UINT msg,WPARAM a,LPARAM b){
    HWND w=GetParent(edit);
    if(w && (msg==WM_SETCURSOR || (msg>=WM_MOUSEFIRST && msg<=WM_MOUSELAST))){
        POINT pt{short(LOWORD(b)),short(HIWORD(b))};
        if(msg==WM_SETCURSOR) GetCursorPos(&pt);
        else if(msg!=WM_MOUSEWHEEL && msg!=WM_MOUSEHWHEEL) ClientToScreen(sheet,&pt);
        RECT bounds;
        GetWindowRect(edit,&bounds);
        HWND target=PtInRect(&bounds,pt)?edit:w;
        if(msg==WM_SETCURSOR){
            SetCursor(LoadCursor(nullptr,target==edit?IDC_IBEAM:IDC_ARROW));
            return TRUE;
        }
        if(msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN || msg==WM_LBUTTONDBLCLK){
            SetForegroundWindow(w);
            SetFocus(edit);
        }
        if(msg==WM_MOUSEWHEEL || msg==WM_MOUSEHWHEEL) return SendMessage(edit,msg,a,b);
        ScreenToClient(target,&pt);
        return SendMessage(target,msg,a,MAKELPARAM(pt.x,pt.y));
    }
    return DefWindowProc(sheet,msg,a,b);
}
void applyGlass(HWND w){
    LONG style=GetWindowLong(w,GWL_EXSTYLE);
    if(transparency){
        if(!backdrop){
            WNDCLASS wc{};
            wc.lpfnWndProc=sheetProc;
            wc.hInstance=GetModuleHandle(nullptr);
            wc.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);
            wc.style=CS_DBLCLKS;
            wc.lpszClassName=L"LightCalcSheet";
            RegisterClass(&wc);
            backdrop=CreateWindowEx(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_LAYERED,
                wc.lpszClassName,nullptr,WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
        }
        SetWindowLong(w,GWL_EXSTYLE,style|WS_EX_LAYERED);
        if(!backdrop || !SetLayeredWindowAttributes(backdrop,0,BYTE((255*(100-transparency)+50)/100),LWA_ALPHA)
           || !SetLayeredWindowAttributes(w,paper,255,LWA_COLORKEY)) transparency=0;
    }
    if(!transparency) SetWindowLong(w,GWL_EXSTYLE,style&~WS_EX_LAYERED);
    SendMessage(edit,EM_SETBKGNDCOLOR,!transparency,paper);
    syncSheet(w);
    RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN|RDW_ERASE);
}
void options(HWND w){
    auto m=GetSubMenu(GetMenu(w),1);
    CheckMenuRadioItem(m,Auto,Fixed6,digits<0?Auto:Auto+digits/2,MF_BYCOMMAND);
    CheckMenuItem(m,Group,group?MF_CHECKED:MF_UNCHECKED);
    CheckMenuItem(m,Pin,pinned?MF_CHECKED:MF_UNCHECKED);
    CheckMenuItem(m,Remember,remember?MF_CHECKED:MF_UNCHECKED);
    SetWindowPos(w,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    if(transparency || (GetWindowLong(w,GWL_EXSTYLE)&WS_EX_LAYERED)) applyGlass(w);
    for(int id=Opaque;id<=Glass50;++id)
        if(levels[id-Opaque]==transparency) CheckMenuRadioItem(glassMenu,Opaque,Glass50,id,MF_BYCOMMAND);
    refresh(w);
}
void eraseDraft(){
    HKEY k;
    if(RegOpenKeyEx(HKEY_CURRENT_USER,key,0,KEY_SET_VALUE,&k)==ERROR_SUCCESS){
        RegDeleteValue(k,L"Text");
        RegCloseKey(k);
    }
}
struct Settings {RECT rect; int precision,grouped,restore,above;};
bool save(HWND w){
    WINDOWPLACEMENT wp{sizeof(wp)};
    GetWindowPlacement(w,&wp);
    Settings cfg{wp.rcNormalPosition,digits,group,remember,pinned};
    if(RegSetKeyValue(HKEY_CURRENT_USER,key,L"Transparency",REG_DWORD,&transparency,sizeof(transparency))) return false;
    if(RegSetKeyValue(HKEY_CURRENT_USER,key,L"Settings",REG_BINARY,&cfg,sizeof(cfg))) return false;
    if(remember){
        auto s=content();
        return ERROR_SUCCESS==RegSetKeyValue(HKEY_CURRENT_USER,key,L"Text",REG_SZ,s.c_str(),DWORD((s.size()+1)*2));
    }
    eraseDraft();
    return true;
}
void restore(HWND w){
    DWORD value=0,bytes=sizeof(value);
    transparency=25;
    pinned=true;
    bool savedGlass=false;
    if(!RegGetValue(HKEY_CURRENT_USER,key,L"Transparency",RRF_RT_REG_DWORD,nullptr,&value,&bytes))
        for(auto level:levels) if(value==level){transparency=value; savedGlass=true;}
    Settings cfg{};
    DWORD size=sizeof(cfg);
    if(RegGetValue(HKEY_CURRENT_USER,key,L"Settings",RRF_RT_REG_BINARY,nullptr,&cfg,&size)
       || size!=sizeof(cfg)) return;
    RECT r=cfg.rect;
    if(r.left>=-100000 && r.top>=-100000 && r.right<=100000 && r.bottom<=100000 &&
       r.right>r.left && r.bottom>r.top && r.right-r.left<16000 && r.bottom-r.top<16000 &&
       MonitorFromRect(&r,MONITOR_DEFAULTTONULL)){
        WINDOWPLACEMENT wp{sizeof(wp)};
        wp.showCmd=SW_HIDE;
        wp.rcNormalPosition=r;
        SetWindowPlacement(w,&wp);
    }
    if(cfg.precision==2||cfg.precision==4||cfg.precision==6) digits=cfg.precision;
    group=cfg.grouped!=0;
    remember=cfg.restore!=0;
    if(savedGlass) pinned=cfg.above!=0;
    if(remember){
        wstring s(limit*2+1,0);
        size=DWORD(s.size()*2);
        if(!RegGetValue(HKEY_CURRENT_USER,key,L"Text",RRF_RT_REG_SZ,nullptr,s.data(),&size))
            SetWindowText(edit,s.c_str());
    }
}
void layout(HWND w){
    RECT r;
    GetClientRect(w,&r);
    split=r.right-std::min(px(300),std::max(px(185),int(r.right/3)));
    MoveWindow(edit,left(),top(),std::max(1,split-left()),
               std::max(1,int(r.bottom)-top()-bottom()),TRUE);
    InvalidateRect(w,nullptr,FALSE);
}
int lineY(int i){
    LRESULT index=SendMessage(edit,EM_LINEINDEX,i,0);
    POINTL point{};
    SendMessage(edit,EM_POSFROMCHAR,WPARAM(&point),index);
    return top()+point.y;
}
void paint(HWND w){
    PAINTSTRUCT ps;
    HDC dc=BeginPaint(w,&ps);
    RECT r;
    GetClientRect(w,&r);
    int width=r.right,height=r.bottom-bottom();
    auto old=SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);
    auto fill=[&](RECT a,COLORREF c){
        SetDCBrushColor(dc,c);
        FillRect(dc,&a,(HBRUSH)GetStockObject(DC_BRUSH));
    };
    auto label=[&](RECT a,const wstring& s,COLORREF c,UINT align=DT_LEFT){
        SetTextColor(dc,c);
        DrawText(dc,s.c_str(),-1,&a,align|DT_NOPREFIX|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    };
    constexpr COLORREF ink=RGB(31,52,70),muted=RGB(81,102,119),teal=RGB(0,104,90);
    fill(r,RGB(245,248,250));
    if(transparency) fill({0,top(),width,height},paper);
    else fill({split,top(),width,height},RGB(240,249,246));
    fill({0,0,width,top()},ink);
    label({left(),0,split,top()},L"算式",RGB(255,255,255));
    label({split,0,width-px(16),top()},L"结果",RGB(152,235,211),DT_RIGHT);
    int selected=current();
    SaveDC(dc);
    IntersectClipRect(dc,0,top(),width,height);
    for(int i=int(SendMessage(edit,EM_GETFIRSTVISIBLELINE,0,0));i>=0 && i<int(rows.size());++i){
        int y=lineY(i);
        if(y>=height) break;
        int next=i+1<int(rows.size())?lineY(i+1):y+px(24);
        if(i==selected && !transparency) fill({split,y,width,next},RGB(213,241,232));
        label({0,y,left()-px(10),next},std::to_wstring(i+1),muted,DT_RIGHT);
        auto& s=rows[i];
        label({split+px(4),y,width-px(16),next},s,
              !s.empty() && calc::letter(s[0])?RGB(171,57,43):teal,DT_RIGHT);
    }
    RestoreDC(dc,-1);
    label({px(12),height,width,r.bottom},L"第 "+std::to_wstring(selected+1)+L" 行",muted);
    label({px(100),height,width-px(16),r.bottom},pinned?L"已置顶   ·   F2 取消置顶":L"双击结果复制   ·   F1 用法",muted,DT_RIGHT);
    SelectObject(dc,old);
    EndPaint(w,&ps);
}
void command(HWND w,int id){
    switch(id){
    case Undo: SendMessage(edit,WM_UNDO,0,0); break;
    case Redo: SendMessage(edit,EM_REDO,0,0); break;
    case SelectAll: SendMessage(edit,EM_SETSEL,0,-1); break;
    case CopyResult: copyRow(w,current()); break;
    case Clear:
        SendMessage(edit,EM_SETSEL,0,-1);
        SendMessage(edit,EM_REPLACESEL,TRUE,LPARAM(L"")); break;
    case Pin: pinned=!pinned; break;
    case Group: group=!group; break;
    case Remember: remember=!remember; if(!remember) eraseDraft(); break;
    case About:{
        MSGBOXPARAMS box{sizeof(box)};
        box.hwndOwner=w;
        box.hInstance=GetModuleHandle(nullptr);
        box.lpszCaption=L"关于轻算";
        box.lpszText=L"轻算  LightCalc   v" VERSION_TEXT L"\n多行表达式计算器\n\n"
                     L"开发者　" AUTHOR L"\n邮箱　　" EMAIL;
        box.dwStyle=MB_OK|MB_USERICON;
        box.lpszIcon=MAKEINTRESOURCE(APP_ICON);
        MessageBoxIndirect(&box);
        return;
    }
    case Help:
        MessageBox(w,L"每行输入一个算式，按 Enter 换行。试试连续输入：\n\n"
                     L"单价 = 35.6\n数量 = 120\n单价 * 数量 * 85%\n\n"
                     L"支持 +  −  ×  ÷  ^  ( )，15% 表示 0.15。\n"
                     L"函数有 sqrt、abs、round、ln、log（常用对数）\n"
                     L"以及 sin、cos、tan（弧度），圆周率为 pi。\n\n"
                     L"双击结果或按 Ctrl+Enter 复制显示值。\n"
                     L"F2 切换置顶，可在设置中调整背景透明度。\n"
                     L"默认退出时在本机保存算式，可在设置中关闭。",L"轻算 · 用法",MB_OK);
        break;
    default:
        if(id>=Auto && id<=Fixed6) digits=id==Auto?-1:(id-Auto)*2;
        if(id>=Opaque && id<=Glass50) transparency=levels[id-Opaque];
        break;
    }
    options(w);
    SetFocus(edit);
}
LRESULT CALLBACK windowProc(HWND w,UINT msg,WPARAM a,LPARAM b){
    switch(msg){
    case WM_WINDOWPOSCHANGED:
        syncSheet(w);
        break;
    case WM_CREATE:
        edit=CreateWindowEx(0,MSFTEDIT_CLASS,L"",WS_CHILD|WS_VISIBLE|ES_MULTILINE|
            ES_AUTOVSCROLL|ES_AUTOHSCROLL|WS_VSCROLL|WS_HSCROLL|ES_WANTRETURN,
            0,0,1,1,w,nullptr,GetModuleHandle(nullptr),nullptr);
        if(!edit) return -1;
        font=CreateFont(-px(16),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,
                        CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        SendMessage(edit,EM_SETTEXTMODE,TM_PLAINTEXT|TM_MULTILEVELUNDO,0);
        SendMessage(edit,WM_SETFONT,WPARAM(font),TRUE);
        SendMessage(edit,EM_EXLIMITTEXT,0,limit);
        SendMessage(edit,EM_SETEVENTMASK,0,ENM_CHANGE|ENM_SCROLL|ENM_SELCHANGE|ENM_UPDATE);
        layout(w);
        return 0;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(b)->ptMinTrackSize={px(470),px(260)};
        return 0;
    case WM_SIZE: if(edit && a!=SIZE_MINIMIZED) layout(w); return 0;
    case WM_SETFOCUS: SetFocus(edit); return 0;
    case WM_COMMAND:
        if(b && HWND(b)==edit){
            if(HIWORD(a)==EN_CHANGE) refresh(w);
            else if(HIWORD(a)==EN_MAXTEXT)
                MessageBox(w,L"已达输入上限，超出部分未录入。",L"轻算",MB_ICONWARNING);
            else InvalidateRect(w,nullptr,FALSE);
        } else if(!b) command(w,LOWORD(a));
        return 0;
    case WM_NOTIFY: InvalidateRect(w,nullptr,FALSE); return 0;
    case WM_PAINT: paint(w); return 0;
    case WM_LBUTTONDBLCLK:{
        RECT r;
        GetClientRect(w,&r);
        int y=HIWORD(b);
        if(LOWORD(b)>=split && y>=top() && y<r.bottom-bottom()){
            POINTL pt{1,y-top()};
            int i=int(SendMessage(edit,EM_LINEFROMCHAR,SendMessage(edit,EM_CHARFROMPOS,0,LPARAM(&pt)),0));
            if(i>=0 && i<int(rows.size()) && y<lineY(i)+px(32)) copyRow(w,i);
        }
        return 0;
    }
    case WM_CLOSE:
        if(!save(w) && MessageBox(w,L"无法保存设置或算式。仍要退出吗？",L"轻算",
                                  MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES) return 0;
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        if(backdrop) DestroyWindow(backdrop);
        backdrop=nullptr;
        PostQuitMessage(0); return 0;
    case WM_NCDESTROY: DeleteObject(font); edit=nullptr; break;
    }
    return DefWindowProc(w,msg,a,b);
}
HWND createApp(HINSTANCE h){
    SetProcessDPIAware();
    HDC dc=GetDC(nullptr);
    scale=GetDeviceCaps(dc,LOGPIXELSX);
    ReleaseDC(nullptr,dc);
    if(!LoadLibraryEx(L"msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)){
        wchar_t path[MAX_PATH]{};
        UINT len=GetSystemDirectory(path,MAX_PATH);
        if(!len || len>MAX_PATH-16) return nullptr;
        wcscat_s(path,L"\\msftedit.dll");
        if(!LoadLibrary(path)) return nullptr;
    }
    WNDCLASS wc{};
    wc.hInstance=h;
    wc.hIcon=LoadIcon(h,MAKEINTRESOURCE(APP_ICON));
    wc.style=CS_DBLCLKS;
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.lpfnWndProc=windowProc;
    wc.lpszClassName=L"LightCalcDesktop";
    RegisterClass(&wc);
    return CreateWindow(wc.lpszClassName,L"轻算  ·  " AUTHOR L"  |  " EMAIL,
        WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,px(720),px(480),nullptr,menus(),h,nullptr);
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,LPWSTR,int show){
    HWND w=createApp(h);
    if(!w) return 1;
    restore(w);
    options(w);
    ShowWindow(w,show);
    UpdateWindow(w);
    MSG msg{};
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(msg.message==WM_KEYDOWN){
            if(msg.wParam==VK_F1){command(w,Help);continue;}
            if(msg.wParam==VK_F2){
                if(!(msg.lParam&(1L<<30))) command(w,Pin);
                continue;
            }
            if(GetKeyState(VK_CONTROL)<0 && msg.wParam==VK_RETURN){command(w,CopyResult);continue;}
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
