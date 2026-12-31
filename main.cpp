#define UNICODE
#define _UNICODE
#define NOMINMAX
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
#include <richedit.h>
#include <tom.h>
#include <commctrl.h>
#pragma comment(lib,"comctl32.lib")
#include <vector>
#include <algorithm>
#include "calc.h"
#include "resource.h"

using std::wstring;
enum Command {Undo=101,Redo,SelectAll,CopyResult,Clear,Auto,Fixed2,Fixed4,Fixed6,Group,Pin,Remember,Help,About,
              Opaque,Glass15,Glass25,Glass30,Glass50,
              Panel,Width8,Width16,Width32,Width64,SignedMode,Upper,Prefix,Padding,
              Follow,Decimal,Hex,Octal,Binary,CopyHex,CopyDec,CopyOct,CopyBin,
              Green,Blue,Purple,Gray,NewPage,ClosePage,RenamePage,NextPage,PrevPage};
constexpr COLORREF inks[]={RGB(20,112,58),RGB(25,87,175),RGB(122,54,157),RGB(88,98,109)};
DWORD inkIndex=0;
HMENU inkMenu;
constexpr int bases[]={0,10,16,8,2};
constexpr int panelBases[]={16,10,8,2};
struct Preferences {
    DWORD panel=0,width=2,sign=0,upper=1,prefix=1,padding=1,output=1;
    calc::Mode mode() const {return {8<<width,sign!=0,bases[output],upper!=0,prefix!=0};}
} prefs;
struct Result {calc::Value value; bool valid=false;};
std::vector<Result> values;
HFONT mono;
void layout(HWND w);
constexpr DWORD levels[]={0,15,25,30,50};
DWORD transparency=25;
HWND backdrop;
HMENU glassMenu;
constexpr COLORREF paper=RGB(254,254,254);
HWND edit;
HFONT font,resultBold;
std::vector<wstring> rows;
int digits=-1,split,scale=96;
bool group=false,pinned=true,remember=true;
constexpr int limit=65535;
const wchar_t* key=L"Software\\LightCalcDesktop";
int px(int n){return MulDiv(n,scale,96);}
int tabHeight(){return px(34);}
int top(){return tabHeight()+px(40);}
int left(){return px(54);}
int bottom(){return px(prefs.panel?222:32);}

wstring content(HWND control=edit){
    wstring s(GetWindowTextLength(control)+1,0);
    s.resize(GetWindowText(control,s.data(),int(s.size())));
    return s;
}
// TOM ranges leave the live selection and scroll position alone.
void colorRange(ITextDocument* doc,long start,long end,long color){
    if(start>=end) return;
    ITextRange* range=nullptr;
    if(FAILED(doc->Range(start,end,&range))) return;
    ITextFont* face=nullptr;
    if(SUCCEEDED(range->GetFont(&face))){
        long old=0;
        if(SUCCEEDED(face->GetForeColor(&old)) && old!=color) face->SetForeColor(color);
        face->Release();
    }
    range->Release();
}
void highlight(const std::vector<CHARRANGE>& comments,long length){
    IUnknown* ole=nullptr;
    if(!SendMessage(edit,EM_GETOLEINTERFACE,0,LPARAM(&ole))) return;
    ITextDocument* doc=nullptr;
    ole->QueryInterface(IID_PPV_ARGS(&doc));
    ole->Release();
    if(!doc) return;
    long count=0;
    if(SUCCEEDED(doc->Undo(tomSuspend,&count))){
        doc->Freeze(&count);
        long pos=0;
        for(auto span:comments){
            colorRange(doc,pos,span.cpMin,tomAutoColor);
            colorRange(doc,span.cpMin,span.cpMax,long(inks[inkIndex]));
            pos=span.cpMax;
        }
        colorRange(doc,pos,length,tomAutoColor);
        doc->Unfreeze(&count);
        doc->Undo(tomResume,&count);
    }
    doc->Release();
}
void refresh(HWND w){
    static bool updating=false;
    if(updating) return;
    updating=true;
    auto s=content();
    std::vector<CHARRANGE> comments;
    long offset=0;
    rows.clear();
    values.clear();
    calc::Vars vars;
    size_t start=0;
    for(size_t i=0;i<=s.size();++i){
        if(i<s.size() && s[i]!=L'\r' && s[i]!=L'\n') continue;
        Result row;
        auto line=s.substr(start,i-start);
        size_t marker=calc::commentStart(line);
        if(marker<line.size()) comments.push_back({offset+long(marker),offset+long(line.size())});
        // Rich Edit stores a paragraph break as one character even for CRLF input.
        offset+=long(line.size())+1;
        rows.push_back(calc::evaluate(std::move(line),vars,digits,group,prefs.mode(),&row.value,&row.valid));
        values.push_back(row);
        if(i+1<s.size() && s[i]==L'\r' && s[i+1]==L'\n') ++i;
        start=i+1;
    }
    highlight(comments,offset-1);
    updating=false;
    InvalidateRect(w,nullptr,FALSE);
}
int current(){
    return int(SendMessage(edit,EM_LINEFROMCHAR,WPARAM(-1),0));
}
void copyText(HWND w,const wstring& text){
    if(text.empty()) return;
    size_t size=(text.size()+1)*sizeof(wchar_t);
    HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,size);
    if(!mem) return;
    if(auto data=GlobalLock(mem)){
        memcpy(data,text.c_str(),size);
        GlobalUnlock(mem);
        if(OpenClipboard(w)){
            if(EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,mem)) mem=nullptr;
            CloseClipboard();
        }
    }
    if(mem) GlobalFree(mem);
}
void copyRow(HWND w,int i){
    if(i>=0 && i<int(rows.size())) copyText(w,rows[i]);
}
wstring converted(int index,int base,bool display){
    if(index<0 || index>=int(values.size()) || !values[index].valid) return display?L"—":L"";
    auto m=prefs.mode();
    try {
        auto v=calc::decode(values[index].value.raw(m),m);
        int pad=prefs.padding?(base==2?m.bits:base==16?m.bits/4:0):0;
        auto s=calc::radix(v,base,pad,m);
        if(display && base==2){
            int start=m.prefix?2:0;
            for(int pos=int(s.size())-8;pos>start;pos-=8) s.insert(pos,L" ");
        }
        return s;
    } catch(const wchar_t* error){return display?error:L"";}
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
    inkMenu=CreatePopupMenu();
    AppendMenu(inkMenu,0,Green,L"绿色（默认）");
    AppendMenu(inkMenu,0,Blue,L"蓝色");
    AppendMenu(inkMenu,0,Purple,L"紫色");
    AppendMenu(inkMenu,0,Gray,L"灰色");
    AppendMenu(s,MF_POPUP,UINT_PTR(inkMenu),L"注释颜色");
    AppendMenu(s,0,Remember,L"退出时记住算式");
    AppendMenu(bar,MF_POPUP,UINT_PTR(e),L"编辑(&E)");
    AppendMenu(bar,MF_POPUP,UINT_PTR(s),L"设置(&S)");
    HMENU radix=CreatePopupMenu();
    AppendMenu(radix,0,Panel,L"进制转换面板\tF3");
    AppendMenu(radix,MF_SEPARATOR,0,nullptr);
    const wchar_t* names[]={L"跟随输入",L"十进制 DEC",L"十六进制 HEX",L"八进制 OCT",L"二进制 BIN"};
    for(int i=0;i<5;++i) AppendMenu(radix,0,Follow+i,names[i]);
    AppendMenu(radix,MF_SEPARATOR,0,nullptr);
    for(int i=0;i<4;++i) AppendMenu(radix,0,Width8+i,(std::to_wstring(8<<i)+L" 位").c_str());
    AppendMenu(radix,0,SignedMode,L"有符号");
    AppendMenu(radix,MF_SEPARATOR,0,nullptr);
    AppendMenu(radix,0,Upper,L"十六进制大写");
    AppendMenu(radix,0,Prefix,L"显示进制前缀");
    AppendMenu(radix,0,Padding,L"面板 HEX / BIN 补零");
    AppendMenu(bar,MF_POPUP,UINT_PTR(radix),L"进制(&B)");
    HMENU pagesMenu=CreatePopupMenu();
    AppendMenu(pagesMenu,0,NewPage,L"新建页面\tCtrl+T");
    AppendMenu(pagesMenu,0,RenamePage,L"重命名页面\tCtrl+Shift+R");
    AppendMenu(pagesMenu,0,ClosePage,L"关闭当前页\tCtrl+W");
    AppendMenu(pagesMenu,MF_SEPARATOR,0,nullptr);
    AppendMenu(pagesMenu,0,NextPage,L"下一页\tCtrl+Tab");
    AppendMenu(pagesMenu,0,PrevPage,L"上一页\tCtrl+Shift+Tab");
    AppendMenu(bar,MF_POPUP,UINT_PTR(pagesMenu),L"页面(&P)");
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
    bool wasLayered=(style&WS_EX_LAYERED)!=0;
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
        if(!wasLayered){
            // Keep the caption in the opaque Win32 frame. A compositor-drawn
            // caption on a color-keyed window can pass input to windows below.
            DWMNCRENDERINGPOLICY policy=DWMNCRP_DISABLED;
            DwmSetWindowAttribute(w,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy));
            SetWindowLong(w,GWL_EXSTYLE,style|WS_EX_LAYERED);
        }
        if(!backdrop || !SetLayeredWindowAttributes(backdrop,0,BYTE((255*(100-transparency)+50)/100),LWA_ALPHA)
           || !SetLayeredWindowAttributes(w,paper,255,LWA_COLORKEY)) transparency=0;
    }
    if(!transparency){
        SetWindowLong(w,GWL_EXSTYLE,style&~WS_EX_LAYERED);
        DWMNCRENDERINGPOLICY policy=DWMNCRP_USEWINDOWSTYLE;
        DwmSetWindowAttribute(w,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy));
    }
    if(wasLayered!=bool(transparency))
        SetWindowPos(w,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    SendMessage(edit,EM_SETBKGNDCOLOR,!transparency,paper);
    syncSheet(w);
    RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN|RDW_ERASE);
}
void options(HWND w){
    CheckMenuRadioItem(inkMenu,Green,Gray,Green+inkIndex,MF_BYCOMMAND);
    HMENU radix=GetSubMenu(GetMenu(w),2);
    CheckMenuRadioItem(radix,Width8,Width64,Width8+prefs.width,MF_BYCOMMAND);
    CheckMenuRadioItem(radix,Follow,Binary,Follow+prefs.output,MF_BYCOMMAND);
    auto tick=[&](UINT id,DWORD on){CheckMenuItem(radix,id,on?MF_CHECKED:MF_UNCHECKED);};
    tick(Panel,prefs.panel);
    tick(SignedMode,prefs.sign);
    tick(Upper,prefs.upper);
    tick(Prefix,prefs.prefix);
    tick(Padding,prefs.padding);
    auto m=GetSubMenu(GetMenu(w),1);
    CheckMenuRadioItem(m,Auto,Fixed6,digits<0?Auto:Auto+digits/2,MF_BYCOMMAND);
    CheckMenuItem(m,Group,group?MF_CHECKED:MF_UNCHECKED);
    CheckMenuItem(m,Pin,pinned?MF_CHECKED:MF_UNCHECKED);
    CheckMenuItem(m,Remember,remember?MF_CHECKED:MF_UNCHECKED);
    SetWindowPos(w,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    if(transparency || (GetWindowLong(w,GWL_EXSTYLE)&WS_EX_LAYERED)) applyGlass(w);
    for(int id=Opaque;id<=Glass50;++id)
        if(levels[id-Opaque]==transparency) CheckMenuRadioItem(glassMenu,Opaque,Glass50,id,MF_BYCOMMAND);
    if(prefs.panel && !IsIconic(w) && !IsZoomed(w)){
        RECT r;
        GetWindowRect(w,&r);
        if(r.bottom-r.top<px(434)) SetWindowPos(w,nullptr,0,0,r.right-r.left,px(434),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    layout(w);
    syncSheet(w);
    refresh(w);
}
#include "pages.h"
void eraseDraft(){
    HKEY k;
    if(RegOpenKeyEx(HKEY_CURRENT_USER,key,0,KEY_SET_VALUE,&k)==ERROR_SUCCESS){
        RegDeleteValue(k,L"Text");
        RegDeleteValue(k,L"PagesV1");
        RegCloseKey(k);
    }
}
struct Settings {RECT rect; int precision,grouped,restore,above;};
bool save(HWND w){
    if(RegSetKeyValue(HKEY_CURRENT_USER,key,L"CommentColor",REG_DWORD,&inkIndex,sizeof(inkIndex))) return false;
    WINDOWPLACEMENT wp{sizeof(wp)};
    GetWindowPlacement(w,&wp);
    if(RegSetKeyValue(HKEY_CURRENT_USER,key,L"Radix",REG_BINARY,&prefs,sizeof(prefs))) return false;
    Settings cfg{wp.rcNormalPosition,digits,group,remember,pinned};
    if(RegSetKeyValue(HKEY_CURRENT_USER,key,L"Transparency",REG_DWORD,&transparency,sizeof(transparency))) return false;
    if(RegSetKeyValue(HKEY_CURRENT_USER,key,L"Settings",REG_BINARY,&cfg,sizeof(cfg))) return false;
    if(remember) return savePages();
    eraseDraft();
    return true;
}
void restore(HWND w){
    DWORD inkBytes=sizeof(inkIndex);
    if(RegGetValue(HKEY_CURRENT_USER,key,L"CommentColor",RRF_RT_REG_DWORD,nullptr,&inkIndex,&inkBytes)
       || inkIndex>=_countof(inks)) inkIndex=0;
    Preferences saved{};
    DWORD length=sizeof(saved);
    prefs={};
    if(!RegGetValue(HKEY_CURRENT_USER,key,L"Radix",RRF_RT_REG_BINARY,nullptr,&saved,&length)
       && length==sizeof(saved) && saved.width<4 && saved.output<5 && saved.sign<=1
       && saved.panel<=1 && saved.upper<=1 && saved.prefix<=1 && saved.padding<=1) prefs=saved;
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
    if(remember && !restorePages(w)){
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
    MoveWindow(tabs,0,0,std::max(1,int(r.right)-px(76)),tabHeight(),TRUE);
    MoveWindow(addButton,r.right-px(76),0,px(76)-px(38),tabHeight(),TRUE);
    MoveWindow(closeButton,r.right-px(38),0,px(38),tabHeight(),TRUE);
    EnableWindow(closeButton,pages.size()>1);
    EnableMenuItem(GetMenu(w),ClosePage,pages.size()>1?MF_ENABLED:MF_GRAYED);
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
// Coordinates are relative to the top of the conversion panel.
int panelHit(int x,int y,int width){
    if(y<0) return 0;
    if(y<px(40)){
        if(x>=width-px(52)) return Panel;
        if(x>=px(108) && x<px(284)) return Width8+(x-px(108))*4/(px(284)-px(108));
        if(x>=px(292) && x<px(382)) return SignedMode;
    }
    if(x>=width-px(66) && y>=px(40) && y<px(190))
        return CopyHex+std::min(3,(y-px(40))/px(32));
    return 0;
}
void invalidateRows(HWND w,bool selection){
    RECT area;
    GetClientRect(w,&area);
    area.top=top();
    if(!selection) area.bottom-=bottom();
    InvalidateRect(w,&area,FALSE);
}
void paint(HWND w){
    PAINTSTRUCT ps;
    HDC target=BeginPaint(w,&ps);
    RECT dirty=ps.rcPaint;
    int dx=dirty.right-dirty.left,dy=dirty.bottom-dirty.top;
    if(dx<=0 || dy<=0){EndPaint(w,&ps); return;}
    // Present the gutter and results together, without exposing the background fill.
    HDC buffer=CreateCompatibleDC(target);
    HBITMAP bitmap=buffer?CreateCompatibleBitmap(target,dx,dy):nullptr;
    HGDIOBJ prior=bitmap?SelectObject(buffer,bitmap):nullptr;
    HDC dc=prior?buffer:target;
    if(prior) SetViewportOrgEx(dc,-dirty.left,-dirty.top,nullptr);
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
    label({left(),tabHeight(),split,top()},L"算式",RGB(255,255,255));
    label({split,tabHeight(),width-px(16),top()},L"结果",RGB(152,235,211),DT_RIGHT);
    int selected=current();
    SaveDC(dc);
    IntersectClipRect(dc,0,top(),width,height);
    for(int i=int(SendMessage(edit,EM_GETFIRSTVISIBLELINE,0,0));i>=0 && i<int(rows.size());++i){
        int y=lineY(i);
        if(y>=height) break;
        int next=i+1<int(rows.size())?lineY(i+1):y+px(24);
        label({0,y,left()-px(10),next},std::to_wstring(i+1),muted,DT_RIGHT);
        if(rows[i].empty()) continue;
        COLORREF color=values[i].valid?teal:RGB(171,57,43);
        if(i==selected){
            fill({split,y,width,next},color);
            color=RGB(255,255,255);
            if(resultBold) SelectObject(dc,resultBold);
        }
        label({split+px(4),y,width-px(16),next},rows[i],color,DT_RIGHT);
        if(i==selected) SelectObject(dc,font);
    }
    RestoreDC(dc,-1);
    if(prefs.panel){
        int y=height;
        fill({0,y,width,y+px(40)},ink);
        label({px(12),y,px(108),y+px(40)},L"进制转换",RGB(235,245,250));
        for(int i=0;i<4;++i){
            RECT box{px(108+44*i),y+px(5),px(150+44*i),y+px(35)};
            if(i==int(prefs.width)) fill(box,RGB(154,238,215));
            label(box,std::to_wstring(8<<i),i==int(prefs.width)?ink:RGB(255,255,255),DT_CENTER);
        }
        label({px(292),y,px(382),y+px(40)},prefs.sign?L"有符号":L"无符号",RGB(154,238,215),DT_CENTER);
        label({width-px(52),y,width,y+px(40)},L"收起",RGB(255,255,255),DT_CENTER);
        const wchar_t* names[]={L"HEX",L"DEC",L"OCT",L"BIN"};
        for(int i=0;i<4;++i){
            int row=y+px(40+32*i);
            label({px(12),row,px(60),row+px(32)},names[i],muted);
            auto s=converted(selected,panelBases[i],true);
            SelectObject(dc,mono);
            if(i==3 && s.size()>37){
                auto pos=s.rfind(L' ',37);
                if(pos!=wstring::npos){
                    label({px(62),row+px(21),width-px(67),row+px(51)},s.substr(pos+1),ink);
                    s.resize(pos);
                }
            }
            label({px(62),row,width-px(67),row+px(32)},s,ink);
            SelectObject(dc,font);
            if(!converted(selected,panelBases[i],false).empty())
                label({width-px(66),row,width,row+px(32)},L"复制",teal,DT_CENTER);
        }
        height+=px(190);
    }
    label({px(12),height,width,r.bottom},L"第 "+std::to_wstring(selected+1)+L" 行",muted);
    label({px(100),height,width-px(16),r.bottom},pinned?L"已置顶   ·   F2 取消置顶":L"双击结果复制   ·   F1 用法",muted,DT_RIGHT);
    SelectObject(dc,old);
    if(prior){
        BitBlt(target,dirty.left,dirty.top,dx,dy,buffer,dirty.left,dirty.top,SRCCOPY);
        SelectObject(buffer,prior);
    }
    if(bitmap) DeleteObject(bitmap);
    if(buffer) DeleteDC(buffer);
    EndPaint(w,&ps);
}
void command(HWND w,int id){
    if(id>=NewPage && id<=PrevPage){pageCommand(w,id); return;}
    if(id>=CopyHex && id<=CopyBin){
        copyText(w,converted(current(),panelBases[id-CopyHex],false));
        return;
    }
    switch(id){
    case Panel: prefs.panel^=1; break;
    case SignedMode: prefs.sign^=1; break;
    case Prefix: prefs.prefix^=1; break;
    case Upper: prefs.upper^=1; break;
    case Padding: prefs.padding^=1; break;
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
                     L"单价 = 35.6  // 每件价格\n数量 = 120\n单价 * 数量 * 85%  # 折后总价\n\n"
                     L"用 // 或 # 写整行或行尾注释，可在设置中更改颜色。\n"
                     L"支持 +  −  ×  ÷  ^  ( )，15% 表示 0.15。\n"
                     L"函数有 sqrt、abs、round、ln、log（常用对数）\n"
                     L"以及 sin、cos、tan（弧度），圆周率为 pi。\n\n"
                     L"双击结果或按 Ctrl+Enter 复制显示值。\n"
                     L"Ctrl+T 新建页，Ctrl+Tab 切换，Ctrl+W 关闭。\n"
                     L"双击标签重命名。各页变量独立，显示设置共享。\n"
                     L"F2 切换置顶，可在设置中调整背景透明度。\n"
                     L"F3 进制面板，点击位宽、符号或复制。\n"
                     L"例：hex(0b1010 + 0xFF, 4)、0o77 & 15、1 << 3\n"
                     L"支持 bin、oct、dec、hex、xor、mod 和 | ~ >>。\n"
                     L"默认退出时在本机保存算式，可在设置中关闭。",L"轻算 · 用法",MB_OK);
        break;
    default:
        if(id>=Width8 && id<=Width64) prefs.width=id-Width8;
        if(id>=Follow && id<=Binary) prefs.output=id-Follow;
        if(id>=Green && id<=Gray) inkIndex=id-Green;
        if(id>=Auto && id<=Fixed6) digits=id==Auto?-1:(id-Auto)*2;
        if(id>=Opaque && id<=Glass50) transparency=levels[id-Opaque];
        break;
    }
    options(w);
    SetFocus(edit);
}
// Rich text is only for local syntax colors. Never import clipboard formatting.
WNDPROC originalEditor;
bool slashKey(wchar_t ch){return ch==L'/' || ch==L'／';}
// Preserve comment text, including paths and URLs. The first slash is already
// displayed as a division sign when a second slash completes a comment.
void mathSymbols(wstring& text,wstring prefix={}){
    size_t start=0;
    while(start<text.size()){
        auto end=text.find_first_of(L"\r\n",start);
        if(end==wstring::npos) end=text.size();
        auto marker=calc::commentStart(prefix+text.substr(start,end-start));
        for(size_t i=start;i<end && prefix.size()+i-start<marker;++i){
            if(text[i]==L'*' || text[i]==L'＊') text[i]=L'×';
            else if(slashKey(text[i])) text[i]=L'÷';
        }
        prefix.clear();
        start=end+1;
    }
}
wstring beforeCaret(HWND control,CHARRANGE& range){
    SendMessage(control,EM_EXGETSEL,0,LPARAM(&range));
    LRESULT line=SendMessage(control,EM_EXLINEFROMCHAR,0,range.cpMin);
    LONG start=LONG(SendMessage(control,EM_LINEINDEX,line,0));
    if(start<0 || start>=range.cpMin) return {};
    wstring prefix(range.cpMin-start+1,0);
    TEXTRANGE tr{{start,range.cpMin},prefix.data()};
    prefix.resize(SendMessage(control,EM_GETTEXTRANGE,0,LPARAM(&tr)));
    return prefix;
}
LRESULT CALLBACK editProc(HWND control,UINT msg,WPARAM a,LPARAM b){
    if(msg==WM_SETTEXT && b){
        wstring text=reinterpret_cast<const wchar_t*>(b);
        mathSymbols(text);
        return CallWindowProc(originalEditor,control,msg,a,LPARAM(text.c_str()));
    }
    bool paste=msg==WM_PASTE || (msg==WM_CHAR && a==22) ||
               (msg==WM_KEYDOWN && a==VK_INSERT && GetKeyState(VK_SHIFT)<0);
    bool op=msg==WM_CHAR && (a=='*' || a==L'＊' || slashKey(wchar_t(a)));
    if(paste || op || (msg==EM_REPLACESEL && b)){
        wstring text;
        if(paste){
            if(!OpenClipboard(control)) return 0;
            HANDLE data=GetClipboardData(CF_UNICODETEXT);
            if(data){
                if(auto p=static_cast<const wchar_t*>(GlobalLock(data))){
                    text.assign(p,wcsnlen(p,GlobalSize(data)/sizeof(wchar_t)));
                    GlobalUnlock(data);
                }
            }
            CloseClipboard();
            if(text.empty()) return 0;
        } else if(op) text=wchar_t(a);
        else text=reinterpret_cast<const wchar_t*>(b);
        CHARRANGE range{};
        auto prefix=beforeCaret(control,range);
        bool pair=!text.empty() && slashKey(text.front()) && !prefix.empty() &&
                  prefix.back()==L'÷' && calc::commentStart(prefix)==prefix.size();
        if(pair){
            prefix.pop_back();
            text.insert(0,L"/");
            --range.cpMin;
            SendMessage(control,EM_EXSETSEL,0,LPARAM(&range));
        }
        mathSymbols(text,prefix);
        if(op && !pair) return CallWindowProc(originalEditor,control,msg,text.front(),b);
        return CallWindowProc(originalEditor,control,EM_REPLACESEL,msg==EM_REPLACESEL?a:TRUE,LPARAM(text.c_str()));
    }
    LRESULT result=CallWindowProc(originalEditor,control,msg,a,b);
    // Thumb tracking does not always issue EN_VSCROLL until release.
    if(msg==WM_VSCROLL || msg==WM_MOUSEWHEEL || msg==EM_LINESCROLL)
        invalidateRows(GetParent(control),false);
    return result;
}
HWND createEditor(HWND w){
    HWND control=CreateWindowEx(0,MSFTEDIT_CLASS,L"",WS_CHILD|ES_MULTILINE|
        ES_AUTOVSCROLL|ES_AUTOHSCROLL|WS_VSCROLL|WS_HSCROLL|ES_WANTRETURN,
        0,0,1,1,w,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!control) return nullptr;
    SendMessage(control,EM_SETTEXTMODE,TM_RICHTEXT|TM_MULTILEVELUNDO,0);
    originalEditor=reinterpret_cast<WNDPROC>(SetWindowLongPtr(control,GWLP_WNDPROC,LONG_PTR(editProc)));
    SendMessage(control,WM_SETFONT,WPARAM(font),TRUE);
    SendMessage(control,EM_EXLIMITTEXT,0,limit);
    SendMessage(control,EM_SETEVENTMASK,0,ENM_CHANGE|ENM_SCROLL|ENM_SELCHANGE);
    return control;
}
LRESULT CALLBACK windowProc(HWND w,UINT msg,WPARAM a,LPARAM b){
    switch(msg){
    case WM_WINDOWPOSCHANGED:
        syncSheet(w);
        break;
    case WM_CREATE:{
        mono=CreateFont(-px(14),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,
                        CLEARTYPE_QUALITY,FIXED_PITCH,L"Consolas");
        font=CreateFont(-px(16),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,
                        CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        LOGFONT style{};
        if(GetObject(font,sizeof(style),&style)){
            style.lfWeight=FW_BOLD;
            resultBold=CreateFontIndirect(&style);
        }
        edit=createEditor(w);
        tabs=CreateWindowEx(0,WC_TABCONTROL,L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|TCS_SINGLELINE|TCS_FOCUSNEVER,
            0,0,1,1,w,nullptr,GetModuleHandle(nullptr),nullptr);
        auto button=[&](const wchar_t* label,int id){
            return CreateWindow(L"BUTTON",label,WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,0,0,1,1,
                w,HMENU(INT_PTR(id)),GetModuleHandle(nullptr),nullptr);
        };
        addButton=button(L"＋",NewPage);
        closeButton=button(L"×",ClosePage);
        if(!edit || !tabs || !addButton || !closeButton) return -1;
        tabFont=CreateFont(-px(14),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,
                           CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        for(HWND child:{tabs,addButton,closeButton}){
            SetWindowSubclass(child,stripProc,1,0);
            SendMessage(child,WM_SETFONT,WPARAM(tabFont),TRUE);
        }
        TabCtrl_SetPadding(tabs,px(19),px(4));
        TabCtrl_SetMinTabWidth(tabs,px(88));
        TabCtrl_SetItemSize(tabs,0,tabHeight()-px(2));
        pages={{L"算页 1",{},edit}};
        activePage=0;
        putTab(0,true);
        ShowWindow(edit,SW_SHOWNA);
        layout(w);
        return 0;
    }
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(b)->ptMinTrackSize={px(470),px(prefs.panel?434:294)};
        return 0;
    case WM_SIZE: if(edit && a!=SIZE_MINIMIZED) layout(w); return 0;
    case WM_SETFOCUS: SetFocus(edit); return 0;
    case WM_COMMAND:
        if(b && (HWND(b)==addButton || HWND(b)==closeButton)){
            if(HIWORD(a)==BN_CLICKED) pageCommand(w,LOWORD(a));
        } else if(b && HWND(b)==edit){
            if(HIWORD(a)==EN_CHANGE) refresh(w);
            else if(HIWORD(a)==EN_MAXTEXT)
                MessageBox(w,L"已达输入上限，超出部分未录入。",L"轻算",MB_ICONWARNING);
            else if(HIWORD(a)==EN_VSCROLL) invalidateRows(w,false);
        } else if(!b) command(w,LOWORD(a));
        return 0;
    case WM_DRAWITEM:
        if(a==NewPage || a==ClosePage){
            drawTabButton(*reinterpret_cast<DRAWITEMSTRUCT*>(b));
            return TRUE;
        }
        break;
    case WM_NOTIFY:
        if(reinterpret_cast<NMHDR*>(b)->hwndFrom==tabs){
            UINT code=reinterpret_cast<NMHDR*>(b)->code;
            if(code==TCN_SELCHANGE) selectPage(w,TabCtrl_GetCurSel(tabs));
            if(code==NM_DBLCLK){
                TCHITTESTINFO hit{};
                GetCursorPos(&hit.pt);
                ScreenToClient(tabs,&hit.pt);
                if(TabCtrl_HitTest(tabs,&hit)==activePage) pageCommand(w,RenamePage);
            }
        } else if(reinterpret_cast<NMHDR*>(b)->code==EN_SELCHANGE) invalidateRows(w,true);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paint(w); return 0;
    case WM_LBUTTONDOWN:{
        if(prefs.panel){
            RECT r;
            GetClientRect(w,&r);
            int id=panelHit(LOWORD(b),HIWORD(b)-r.bottom+bottom(),r.right);
            if(id) command(w,id);
        }
        return 0;
    }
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
    case WM_NCDESTROY: DeleteObject(tabFont); DeleteObject(resultBold); DeleteObject(mono); DeleteObject(font); edit=nullptr; break;
    }
    return DefWindowProc(w,msg,a,b);
}
HWND createApp(HINSTANCE h){
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_TAB_CLASSES};
    if(!InitCommonControlsEx(&controls)) return nullptr;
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
    return CreateWindow(wc.lpszClassName,L"轻算 v" VERSION_TEXT,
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
            if(GetKeyState(VK_CONTROL)<0 && GetKeyState(VK_MENU)>=0){
                bool shift=GetKeyState(VK_SHIFT)<0;
                int action=msg.wParam==VK_TAB?(shift?PrevPage:NextPage):
                    msg.wParam=='T'?NewPage:msg.wParam=='W'?ClosePage:
                    shift && msg.wParam=='R'?RenamePage:0;
                if(action){
                    if(!(msg.lParam&(1L<<30))) pageCommand(w,action);
                    continue;
                }
            }
            if(msg.wParam==VK_F1){command(w,Help);continue;}
            if(msg.wParam==VK_F2 || msg.wParam==VK_F3){
                if(!(msg.lParam&(1L<<30))) command(w,msg.wParam==VK_F2?Pin:Panel);
                continue;
            }
            if(GetKeyState(VK_CONTROL)<0 && msg.wParam==VK_RETURN){command(w,CopyResult);continue;}
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
