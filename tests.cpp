#include "calc.h"
#include <cstdio>
using namespace std; using namespace calc; int main(){
    Vars v;
    int count=0, failed=0;
    auto check=[&](wstring expr,wstring expected,int digits=-1,bool group=false){
        ++count;
        if(evaluate(expr,v,digits,group)!=expected) printf("FAIL %d\n",count),++failed;
    };
    check(L"2+3*4",L"14");
    check(L"-2^2",L"-4");
    check(L"2^3^2",L"512");
    check(L"2^-3",L"0.125");
    check(L"单价 = 35.6",L"35.6");
    check(L"单价 × 120",L"4,272.00",2,true);
    check(L"（1＋2）÷ 3",L"1");
    check(L"200*15%",L"30");
    check(L"sqrt(144)+abs(-3)",L"15");
    check(L"0.1+0.2",L"0.3");
    check(L"1/0",L"除数为零");
    check(L"sqrt(-1)",L"超出范围");
    check(L"2+3)",L"格式错误");
    check(L"单价=1+",L"格式错误");
    check(L"单价",L"35.6");
    check(L"未知",L"未定义");
    check(L" ",L"");
    check(wstring(5000,L'-')+L"1",L"嵌套过深");
    check(L"1e308*10",L"超出范围");
    check(L"1,200.5+3",L"1203.5");
    check(L"1,2",L"格式错误");
    check(L"1234567890123456",L"1234567890123456");
    check(L"0.000001",L"1e-06");
    check(L"sin(pi/2)",L"1");
    check(L"ln(1)+log(100)",L"2");
    check(L"round(-2.5)",L"-3");
    check(L"pi=4",L"常量只读");
    check(L"1e+",L"格式错误");
    check(L"1,0000",L"格式错误");
    check(L"-1234567.5",L"-1,234,567.50",2,true);
    check(L"1/3",L"0.3333",4);
    check(L"(-2)^2",L"4");
    check(L"2(3)",L"格式错误");
    check(L"1+(",L"格式错误");
    printf("%d/%d passed\n",count-failed,count);
    return failed!=0;
}
