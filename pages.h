#pragma once
// The active Rich Edit control is shared with the existing calculation view.
// Keep inactive controls for their native selection, scroll and undo history.
struct Page {
    wstring name;
    wstring draft;
    HWND editor=nullptr;
};
constexpr int maxPages=32,maxName=32;
std::vector<Page> pages;
int activePage=0;
HWND tabs,addButton,closeButton;
HWND createEditor(HWND w);
HFONT tabFont;
constexpr COLORREF stripColor=RGB(237,243,247),accent=RGB(0,111,97);
HWND hotButton;

void fillStrip(HDC dc,RECT r,COLORREF color){
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}
// Native tabs still handle hit testing, selection and overflow scrolling.
void drawTabs(HWND control,HDC dc){
    RECT bar;
    GetClientRect(control,&bar);
    int saved=SaveDC(dc);
    fillStrip(dc,bar,stripColor);
    SelectObject(dc,tabFont);
    SetBkMode(dc,TRANSPARENT);
    for(int i=0;i<int(pages.size());++i){
        RECT r;
        if(!TabCtrl_GetItemRect(control,i,&r) || r.right<=0 || r.left>=bar.right) continue;
        r.top=0;
        r.bottom=bar.bottom;
        if(i==activePage){
            fillStrip(dc,r,RGB(255,255,255));
            fillStrip(dc,{r.left,r.bottom-px(3),r.right,r.bottom},accent);
        } else if(i+1!=activePage){
            fillStrip(dc,{r.right-1,px(10),r.right,r.bottom-px(10)},RGB(202,215,224));
        }
        SetTextColor(dc,i==activePage?accent:RGB(69,92,111));
        InflateRect(&r,-px(6),0);
        DrawText(dc,pages[i].name.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    }
    RestoreDC(dc,saved);
}
void drawTabButton(const DRAWITEMSTRUCT& item){
    HDC dc=item.hDC;
    RECT r=item.rcItem;
    bool add=item.hwndItem==addButton;
    bool disabled=(item.itemState&ODS_DISABLED)!=0;
    bool hover=!disabled && hotButton==item.hwndItem;
    int saved=SaveDC(dc);
    fillStrip(dc,r,stripColor);
    int x=r.right/2,y=r.bottom/2;
    if(hover || (item.itemState&ODS_SELECTED)){
        SelectObject(dc,GetStockObject(NULL_PEN));
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc,add?RGB(203,235,228):RGB(252,219,218));
        int d=px(14);
        RoundRect(dc,x-d,y-d,x+d,y+d,px(10),px(10));
    }
    COLORREF color=disabled?RGB(166,181,192):add?accent:hover?RGB(173,43,41):RGB(74,94,110);
    int d=px(add?6:5);
    HPEN pen=CreatePen(PS_SOLID,std::max(2,px(2)),color);
    SelectObject(dc,pen);
    MoveToEx(dc,x-d,add?y:y-d,nullptr);
    LineTo(dc,x+d,add?y:y+d);
    MoveToEx(dc,add?x:x-d,y+d,nullptr);
    LineTo(dc,add?x:x+d,y-d);
    RestoreDC(dc,saved);
    DeleteObject(pen);
}
LRESULT CALLBACK stripProc(HWND control,UINT msg,WPARAM a,LPARAM b,UINT_PTR,DWORD_PTR){
    if(control==tabs){
        if(msg==WM_ERASEBKGND) return 1;
        if(msg==WM_PAINT || msg==WM_PRINTCLIENT){
            PAINTSTRUCT ps{};
            HDC dc=msg==WM_PAINT?BeginPaint(control,&ps):HDC(a);
            drawTabs(control,dc);
            if(msg==WM_PAINT) EndPaint(control,&ps);
            return 0;
        }
    } else if(msg==WM_MOUSEMOVE && hotButton!=control){
        TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,control,0};
        TrackMouseEvent(&tracking);
        hotButton=control;
        InvalidateRect(control,nullptr,FALSE);
    } else if(msg==WM_MOUSELEAVE){
        if(hotButton==control) hotButton=nullptr;
        InvalidateRect(control,nullptr,FALSE);
    }
    return DefSubclassProc(control,msg,a,b);
}

void putTab(int index,bool insert){
    TCITEM item{};
    item.mask=TCIF_TEXT;
    item.pszText=pages[index].name.data();
    if(insert) TabCtrl_InsertItem(tabs,index,&item);
    else TabCtrl_SetItem(tabs,index,&item);
    InvalidateRect(tabs,nullptr,FALSE);
}
bool selectPage(HWND w,int index,bool focus=true){
    if(index<0 || index>=int(pages.size())) return false;
    auto& page=pages[index];
    if(!page.editor){
        page.editor=createEditor(w);
        if(!page.editor){
            TabCtrl_SetCurSel(tabs,activePage);
            MessageBox(w,L"无法创建编辑区，页面内容仍保留。",L"轻算",MB_ICONWARNING);
            return false;
        }
        if(!page.draft.empty()){
            if(!SetWindowText(page.editor,page.draft.c_str())){
                DestroyWindow(page.editor);
                page.editor=nullptr;
                TabCtrl_SetCurSel(tabs,activePage);
                MessageBox(w,L"无法载入此页，已保留原草稿。",L"轻算",MB_ICONWARNING);
                return false;
            }
            page.draft.clear();
        }
    }
    if(edit && edit!=page.editor) ShowWindow(edit,SW_HIDE);
    activePage=index;
    edit=page.editor;
    TabCtrl_SetCurSel(tabs,index);
    InvalidateRect(tabs,nullptr,FALSE);
    SendMessage(edit,EM_SETBKGNDCOLOR,!transparency,paper);
    layout(w);
    ShowWindow(edit,SW_SHOWNA);
    refresh(w);
    if(focus) SetFocus(edit);
    return true;
}
bool pageExists(const wstring& name,int except=-1){
    for(int i=0;i<int(pages.size());++i)
        if(i!=except && pages[i].name==name) return true;
    return false;
}
INT_PTR CALLBACK renameDialog(HWND dlg,UINT msg,WPARAM a,LPARAM){
    if(msg==WM_INITDIALOG){
        SendDlgItemMessage(dlg,PAGE_NAME,EM_SETLIMITTEXT,maxName,0);
        SetDlgItemText(dlg,PAGE_NAME,pages[activePage].name.c_str());
        SendDlgItemMessage(dlg,PAGE_NAME,EM_SETSEL,0,-1);
        return TRUE;
    }
    if(msg!=WM_COMMAND) return FALSE;
    if(LOWORD(a)==IDCANCEL){EndDialog(dlg,IDCANCEL);return TRUE;}
    if(LOWORD(a)!=IDOK) return FALSE;
    wchar_t buf[maxName+1]{};
    GetDlgItemText(dlg,PAGE_NAME,buf,maxName+1);
    wstring name=buf;
    name.erase(0,name.find_first_not_of(L" \t　"));
    name.erase(name.find_last_not_of(L" \t　")+1);
    if(name.empty() || pageExists(name,activePage)){
        MessageBox(dlg,L"请输入非空且不重复的页面名称。",L"轻算",MB_ICONINFORMATION);
        return TRUE;
    }
    pages[activePage].name=name;
    putTab(activePage,false);
    EndDialog(dlg,IDOK);
    return TRUE;
}
void pageCommand(HWND w,int id){
    int count=int(pages.size());
    if(id==NewPage){
        if(count>=maxPages){
            MessageBox(w,L"最多打开 32 页。",L"轻算",MB_ICONINFORMATION);
            return;
        }
        int n=count+1;
        wstring name;
        do {name=L"算页 "+std::to_wstring(n++);} while(pageExists(name));
        pages.push_back({name,{}});
        putTab(count,true);
        if(!selectPage(w,count)){
            TabCtrl_DeleteItem(tabs,count);
            pages.pop_back();
        }
    } else if(id==ClosePage && count>1){
        if(GetWindowTextLength(edit)>0){
            auto prompt=L"关闭“"+pages[activePage].name+L"”并删除此页内容？此操作无法撤销。";
            if(MessageBox(w,prompt.c_str(),L"轻算",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES){
                SetFocus(edit);
                return;
            }
        }
        int removed=activePage;
        HWND old=edit;
        if(!selectPage(w,removed+1<count?removed+1:removed-1)) return;
        DestroyWindow(old);
        pages.erase(pages.begin()+removed);
        TabCtrl_DeleteItem(tabs,removed);
        if(activePage>removed) --activePage;
        TabCtrl_SetCurSel(tabs,activePage);
        InvalidateRect(tabs,nullptr,FALSE);
        layout(w);
    } else if(id==RenamePage){
        DialogBox(GetModuleHandle(nullptr),MAKEINTRESOURCE(PAGE_DIALOG),w,renameDialog);
    } else if(id==NextPage || id==PrevPage){
        selectPage(w,(activePage+(id==NextPage?1:count-1))%count);
    }
    SetFocus(edit);
}

// One registry value keeps the selected index and all UTF-16 name/text pairs together.
bool savePages(){
    wstring data(1,wchar_t(activePage));
    for(auto& page:pages){
        data+=page.name;
        data+=L'\0';
        data+=page.editor?content(page.editor):page.draft;
        data+=L'\0';
    }
    if(RegSetKeyValue(HKEY_CURRENT_USER,key,L"PagesV1",REG_BINARY,data.data(),DWORD(data.size()*2))) return false;
    HKEY k;
    if(!RegOpenKeyEx(HKEY_CURRENT_USER,key,0,KEY_SET_VALUE,&k)){
        RegDeleteValue(k,L"Text");
        RegCloseKey(k);
    }
    return true;
}
bool restorePages(HWND w){
    DWORD bytes=0;
    if(RegGetValue(HKEY_CURRENT_USER,key,L"PagesV1",RRF_RT_REG_BINARY,nullptr,nullptr,&bytes)
        || bytes<8 || bytes%2 || bytes>2*(1+maxPages*(maxName+limit*2+2))) return false;
    wstring data(bytes/2,0);
    if(RegGetValue(HKEY_CURRENT_USER,key,L"PagesV1",RRF_RT_REG_BINARY,nullptr,data.data(),&bytes)
        || bytes!=data.size()*2) return false;
    std::vector<Page> loaded;
    for(size_t pos=1;pos<data.size();){
        auto mid=data.find(L'\0',pos);
        if(mid==wstring::npos || mid==pos || mid-pos>maxName || loaded.size()>=maxPages) return false;
        auto end=data.find(L'\0',mid+1);
        if(end==wstring::npos || end-mid-1>limit*2) return false;
        loaded.push_back({data.substr(pos,mid-pos),data.substr(mid+1,end-mid-1)});
        pos=end+1;
    }
    int index=data[0];
    if(index>=int(loaded.size())) return false;
    for(auto& page:pages) if(page.editor && page.editor!=edit) DestroyWindow(page.editor);
    pages=std::move(loaded);
    TabCtrl_DeleteAllItems(tabs);
    for(int i=0;i<int(pages.size());++i) putTab(i,true);
    pages[index].editor=edit;
    activePage=index;
    SetWindowText(edit,pages[index].draft.c_str());
    pages[index].draft.clear();
    return selectPage(w,index,false);
}
