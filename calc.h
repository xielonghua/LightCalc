#pragma once
#include <string>
#include <map>
#include <cmath>
#include <cwchar>
#include <cerrno>

namespace calc {
using std::wstring;
using Vars=std::map<wstring,double>;

inline bool digit(wchar_t c){return c>=L'0' && c<=L'9';}
inline bool letter(wchar_t c){
    return (c>=L'a' && c<=L'z') || (c>=L'A' && c<=L'Z') ||
           (c>=0x3400 && c<=0x9fff) || c==L'_';
}
inline double checked(double n){
    if(!std::isfinite(n)) throw L"超出范围";
    return n;
}

struct Parser {
    const wchar_t* p;
    Vars& vars;
    int depth=0;
    void skip(){while(*p==L' ' || *p==L'\t' || *p==0x3000) ++p;}
    bool take(wchar_t c){
        skip();
        if(*p!=c) return false;
        ++p;
        return true;
    }
    wstring name(){
        skip();
        auto start=p;
        if(letter(*p)) while(letter(*p)||digit(*p)) ++p;
        return {start,p};
    }
    double number(){
        wstring s;
        while(digit(*p)) s+=*p++;
        if(*p==L','){
            if(s.empty()||s.size()>3) throw L"格式错误";
            while(*p==L','){
                ++p;
                for(int i=0;i<3;++i){
                    if(!digit(*p)) throw L"格式错误";
                    s+=*p++;
                }
            }
        }
        if(*p==L'.'){
            s+=*p++;
            while(digit(*p)) s+=*p++;
        }
        if(*p==L'e'||*p==L'E'){
            s+=*p++;
            if(*p==L'+'||*p==L'-') s+=*p++;
            while(digit(*p)) s+=*p++;
        }
        wchar_t* end;
        errno=0;
        double n=std::wcstod(s.c_str(),&end);
        if(s.empty()||*end) throw L"格式错误";
        if(errno==ERANGE) throw L"超出范围";
        return checked(n);
    }
    double atom(){
        auto id=name();
        if(take(L'(')){
            double n=sum();
            if(!take(L')')) throw L"缺少右括号";
            if(id.empty()) return n;
            if(id==L"sqrt") return checked(std::sqrt(n));
            if(id==L"abs") return std::abs(n);
            if(id==L"sin") return std::sin(n);
            if(id==L"cos") return std::cos(n);
            if(id==L"tan") return std::tan(n);
            if(id==L"ln") return checked(std::log(n));
            if(id==L"log") return checked(std::log10(n));
            if(id==L"round") return std::round(n);
            throw L"未知函数";
        }
        if(id.empty()) return number();
        if(id==L"pi") return 3.141592653589793;
        auto it=vars.find(id);
        if(it==vars.end()) throw L"未定义";
        return it->second;
    }
    // Unary signs bind less tightly than right-associative powers.
    double unary(){
        if(++depth>96) throw L"嵌套过深";
        double n;
        if(take(L'-')) n=-unary();
        else if(take(L'+')) n=unary();
        else {
            n=atom();
            if(take(L'%')) n/=100;
            if(take(L'^')) n=checked(std::pow(n,unary()));
        }
        --depth;
        return n;
    }
    double product(){
        double n=unary();
        for(;;){
            if(take(L'*')) n=checked(n*unary());
            else if(take(L'/')){
                double d=unary();
                if(d==0) throw L"除数为零";
                n=checked(n/d);
            } else return n;
        }
    }
    double sum(){
        double n=product();
        for(;;){
            if(take(L'+')) n=checked(n+product());
            else if(take(L'-')) n=checked(n-product());
            else return n;
        }
    }
    double parse(){
        auto start=p;
        auto id=name();
        if(id.empty()||!take(L'=')){
            p=start;
            id.clear();
        }
        if(id==L"pi") throw L"常量只读";
        double n=sum();
        skip();
        if(*p) throw L"格式错误";
        if(!id.empty()) vars[id]=n;
        return n;
    }
};

inline wstring format(double n,int digits,bool group){
    wchar_t buf[384];
    // Preserve all exact integer digits up to the binary64 safe integer limit.
    if(std::abs(n)>=1e15 && std::abs(n)<=9007199254740991.)
        swprintf_s(buf,L"%.*f",digits>=0 && digits<=12?digits:0,n);
    else if(digits<0 || digits>12 || std::abs(n)>=1e15)
        swprintf_s(buf,L"%.15g",n==0?0.:n);
    else swprintf_s(buf,L"%.*f",digits,n);
    wstring s=buf;
    if(s.find(L'e')!=wstring::npos) return s;
    if(s.front()==L'-' && s.find_first_not_of(L"-0.")==wstring::npos) s.erase(0,1);
    if(group){
        auto pos=s.find(L'.');
        if(pos==wstring::npos) pos=s.size();
        while(pos>3u+(s.front()==L'-')) s.insert(pos-=3,L",");
    }
    return s;
}
inline wstring evaluate(wstring line,Vars& vars,int digits=-1,bool group=false){
    for(auto& c:line){
        if(c>=0xff01 && c<=0xff5e) c-=0xfee0;
        if(c==L'×') c=L'*';
        if(c==L'÷') c=L'/';
        if(c==L'−') c=L'-';
    }
    Parser parser{line.c_str(),vars};
    parser.skip();
    if(!*parser.p) return {};
    try {return format(parser.parse(),digits,group);}
    catch(const wchar_t* error){return error;}
}
}
