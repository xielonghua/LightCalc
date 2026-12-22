#pragma once
#include <string>
#include <map>
#include <cmath>
#include <cwchar>
#include <cerrno>
#include "integer.h"

namespace calc {
using std::wstring;
using Vars=std::map<wstring,Value>;

inline bool digit(wchar_t c){return c>=L'0' && c<=L'9';}
inline bool letter(wchar_t c){
    return (c>=L'a' && c<=L'z') || (c>=L'A' && c<=L'Z') ||
           (c>=0x3400 && c<=0x9fff) || c==L'_';
}
struct Parser {
    const wchar_t* p;
    Vars& vars;
    Mode mode;
    int depth=0,firstBase=10;
    bool arguments=false;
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
    Value literal(int base){
        U n=0;
        auto start=p;
        while(*p){
            int d=digit(*p)?*p-'0':*p>='a'&&*p<='f'?*p-'a'+10:*p>='A'&&*p<='F'?*p-'A'+10:16;
            if(d>=base) break;
            if(n>(UINT64_MAX-d)/base) throw L"整数溢出";
            n=n*base+d;
            ++p;
        }
        if(start==p) throw L"格式错误";
        if(firstBase==10) firstBase=base;
        return n<=mode.mask()?decode(n,mode):Value::integer(n);
    }
    Value number(){
        if(*p=='0'){
            int c=p[1]|32;
            int base=c=='x'?16:c=='o'?8:c=='b'?2:0;
            if(base){p+=2; return literal(base);}
        }
        wstring s;
        while(digit(*p)) s+=*p++;
        if(!arguments && *p==L','){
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
        if(!s.empty() && s.find_first_not_of(L"0123456789")==wstring::npos){
            U n=0;
            for(auto c:s){
                U d=U(c-'0');
                if(n>(UINT64_MAX-d)/10) throw L"整数溢出";
                n=n*10+d;
            }
            return Value::integer(n);
        }
        wchar_t* end;
        errno=0;
        double n=std::wcstod(s.c_str(),&end);
        if(s.empty()||*end) throw L"格式错误";
        if(errno==ERANGE) throw L"超出范围";
        return Value::floating(n);
    }
    Value call(const wstring& id){
        int base=id==L"hex"?16:id==L"bin"?2:id==L"oct"?8:id==L"dec"?10:0;
        bool pair=id==L"xor" || id==L"mod";
        bool prior=arguments;
        arguments=pair || base!=0;
        Value a=expression(),b;
        bool second=arguments && take(',');
        if(second) b=expression().exact();
        arguments=prior;
        if(!take(')')) throw L"缺少右括号";
        if(id.empty()) return a;
        if(base){
            if(b.neg || b.mag>64) throw L"补零位数越界";
            a=a.exact();
            a.base=base;
            a.pad=int(b.mag);
            return a;
        }
        if(pair){
            if(!second) throw L"缺少参数";
            if(id==L"xor") return decode(a.raw(mode)^b.raw(mode),mode);
            a=a.exact();
            if(!b.mag) throw L"除数为零";
            return Value::integer(a.mag%b.mag,a.neg);
        }
        double n=a.number();
        if(id==L"sqrt") return Value::floating(std::sqrt(n));
        if(id==L"abs") return a.real?Value::floating(std::abs(n)):Value::integer(a.mag);
        if(id==L"sin") return Value::floating(std::sin(n));
        if(id==L"cos") return Value::floating(std::cos(n));
        if(id==L"tan") return Value::floating(std::tan(n));
        if(id==L"ln") return Value::floating(std::log(n));
        if(id==L"log") return Value::floating(std::log10(n));
        if(id==L"round") return a.real?Value::floating(std::round(n)):a;
        throw L"未知函数";
    }
    Value atom(){
        auto id=name();
        if(take('(')) return call(id);
        if(id.empty()) return number();
        if(id==L"pi") return Value::floating(3.141592653589793);
        auto it=vars.find(id);
        if(it==vars.end()) throw L"未定义";
        return it->second;
    }
    // Unary signs bind less tightly than right-associative powers.
    Value unary(){
        if(++depth>96) throw L"嵌套过深";
        Value n;
        if(take('-')) n=arithmetic({},unary(),'-');
        else if(take('+')) n=unary();
        else if(take('~')) n=decode(~unary().raw(mode),mode);
        else {
            n=atom();
            if(take('%')) n=arithmetic(n,Value::integer(100),'/');
            if(take('^')) n=power(n,unary());
        }
        --depth;
        return n;
    }
    Value product(){
        Value n=unary();
        for(;;){
            if(take('*')) n=arithmetic(n,unary(),'*');
            else if(take('/')) n=arithmetic(n,unary(),'/');
            else return n;
        }
    }
    Value sum(){
        Value n=product();
        for(;;){
            if(take('+')) n=arithmetic(n,product(),'+');
            else if(take('-')) n=arithmetic(n,product(),'-');
            else return n;
        }
    }
    Value shift(){
        Value n=sum();
        skip();
        while((*p=='<' || *p=='>') && p[1]==*p){
            bool left=*p=='<';
            p+=2;
            Value count=sum().exact();
            if(count.neg || count.mag>=U(mode.bits)) throw L"移位越界";
            int k=int(count.mag);
            U raw=n.raw(mode);
            U result=left?raw<<k:raw>>k;
            if(!left && mode.sign && raw>(mode.mask()>>1)) result|=mode.mask()^(mode.mask()>>k);
            n=decode(result,mode);
            skip();
        }
        return n;
    }
    Value conjunction(){
        Value n=shift();
        while(take('&')) n=decode(n.raw(mode)&shift().raw(mode),mode);
        return n;
    }
    Value expression(){
        Value n=conjunction();
        while(take('|')) n=decode(n.raw(mode)|conjunction().raw(mode),mode);
        return n;
    }
    Value parse(wstring& assignment){
        auto start=p;
        auto id=name();
        if(id.empty()||!take(L'=')){
            p=start;
            id.clear();
        }
        if(id==L"pi") throw L"常量只读";
        Value n=expression();
        skip();
        if(*p) throw L"格式错误";
        assignment=id;
        return n;
    }
};

inline wstring format(Value v,int digits,bool group,Mode mode){
    int base=v.base?v.base:mode.base;
    if(v.base || (base!=10 && (!v.real || std::trunc(v.fp)==v.fp))) return radix(v,base,v.pad,mode);
    double n=v.number();
    wstring s;
    if(!v.real){
        s=radix(v,10,0,mode);
        if(digits>0 && digits<=12) s+=L"."+wstring(digits,L'0');
    } else {
        wchar_t buf[384];
        // Preserve all exact integer digits up to the binary64 safe integer limit.
        if(std::abs(n)>=1e15 && std::abs(n)<=9007199254740991.)
            swprintf_s(buf,L"%.*f",digits>=0 && digits<=12?digits:0,n);
        else if(digits<0 || digits>12 || std::abs(n)>=1e15)
            swprintf_s(buf,L"%.15g",n==0?0.:n);
        else swprintf_s(buf,L"%.*f",digits,n);
        s=buf;
    }
    if(s.find(L'e')!=wstring::npos) return s;
    if(s.front()==L'-' && s.find_first_not_of(L"-0.")==wstring::npos) s.erase(0,1);
    if(group){
        auto pos=s.find(L'.');
        if(pos==wstring::npos) pos=s.size();
        while(pos>3u+(s.front()==L'-')) s.insert(pos-=3,L",");
    }
    return s;
}
inline size_t commentStart(const wstring& line){
    auto slash=[](wchar_t c){return c==L'/' || c==L'／';};
    for(size_t i=0;i<line.size();++i){
        if(line[i]==L'#' || line[i]==L'＃' ||
           (slash(line[i]) && slash(line[i+1]))) return i;
    }
    return line.size();
}
inline wstring evaluate(wstring line,Vars& vars,int digits=-1,bool group=false,Mode mode={},Value* out=nullptr,bool* valid=nullptr){
    line.resize(commentStart(line));
    if(valid) *valid=false;
    for(auto& c:line){
        if(c>=0xff01 && c<=0xff5e) c-=0xfee0;
        if(c==L'×') c=L'*';
        if(c==L'÷') c=L'/';
        if(c==L'−') c=L'-';
    }
    Parser parser{line.c_str(),vars,mode};
    parser.skip();
    if(!*parser.p) return {};
    try {
        wstring assignment;
        Value result=parser.parse(assignment);
        if(!mode.base) mode.base=parser.firstBase;
        wstring text=format(result,digits,group,mode);
        // A display conversion can fail too. Commit only after it succeeds.
        result.base=result.pad=0;
        if(!assignment.empty()) vars[assignment]=result;
        if(out) *out=result;
        if(valid) *valid=true;
        return text;
    }
    catch(const wchar_t* error){return error;}
}
}
