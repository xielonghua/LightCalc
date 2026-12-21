#pragma once
#include <cstdint>
#include <string>
#include <cmath>
#include <algorithm>

namespace calc {
using std::wstring;
using U=uint64_t;
struct Mode {
    int bits=32;
    bool sign=false;
    int base=10; // zero follows the first prefixed literal
    bool upper=true,prefix=true;
    U mask() const {return UINT64_MAX>>(64-bits);}
};

// Sign and magnitude retain UINT64_MAX as well as negative decimal values.
struct Value {
    U mag=0;
    bool neg=false,real=false;
    double fp=0;
    int base=0,pad=0;
    static Value integer(U n,bool minus=false){
        if(minus && n>(U(1)<<63)) throw L"整数溢出";
        return {n,minus && n!=0};
    }
    static Value floating(double n){
        if(!std::isfinite(n)) throw L"超出范围";
        Value v;
        v.real=true;
        v.fp=n;
        return v;
    }
    double number() const {return real?fp:(neg?-double(mag):double(mag));}
    Value exact() const {
        if(!real) return integer(mag,neg);
        if(std::trunc(fp)!=fp) throw L"需要整数";
        if(std::abs(fp)>9007199254740991.) throw L"精度不足";
        return integer(U(std::abs(fp)),fp<0);
    }
    U raw(Mode m) const {
        auto v=exact();
        if(v.mag>m.mask() || (v.neg && v.mag>(U(1)<<(m.bits-1)))) throw L"超出位宽";
        return v.neg?(~v.mag+1)&m.mask():v.mag;
    }
};
inline Value decode(U n,Mode m){
    n&=m.mask();
    if(m.sign && n>(m.mask()>>1)) return Value::integer((~n&m.mask())+1,true);
    return Value::integer(n);
}
inline Value arithmetic(Value a,Value b,wchar_t op){
    double x=a.number(),y=b.number();
    if(op=='/' && y==0) throw L"除数为零";
    if(a.real || b.real || (op=='/' && a.mag%b.mag))
        return Value::floating(op=='+'?x+y:op=='-'?x-y:op=='*'?x*y:x/y);
    if(op=='/') return Value::integer(a.mag/b.mag,a.neg!=b.neg);
    if(op=='*'){
        if(b.mag && a.mag>UINT64_MAX/b.mag) throw L"整数溢出";
        return Value::integer(a.mag*b.mag,a.neg!=b.neg);
    }
    if(op=='-') b.neg=!b.neg;
    if(a.neg!=b.neg){
        if(a.mag<b.mag) std::swap(a,b);
        return Value::integer(a.mag-b.mag,a.neg);
    }
    if(a.mag>UINT64_MAX-b.mag) throw L"整数溢出";
    return Value::integer(a.mag+b.mag,a.neg);
}
inline Value power(Value a,Value b){
    if(a.real || b.real || b.neg) return Value::floating(std::pow(a.number(),b.number()));
    Value result=Value::integer(1);
    while(b.mag){
        if(b.mag&1) result=arithmetic(result,a,'*');
        b.mag>>=1;
        if(b.mag) a=arithmetic(a,a,'*');
    }
    return result;
}
inline wstring radix(Value v,int base,int pad,Mode mode){
    v=v.exact();
    U n=v.neg && base!=10?v.raw(mode):v.mag;
    wstring s;
    auto alphabet=mode.upper?L"0123456789ABCDEF":L"0123456789abcdef";
    do {s+=alphabet[n%base]; n/=base;} while(n);
    while(int(s.size())<pad) s+=L'0';
    std::reverse(s.begin(),s.end());
    if(base==10) return v.neg?L"-"+s:s;
    if(mode.prefix) s.insert(0,base==16?L"0x":base==8?L"0o":L"0b");
    return s;
}
}
