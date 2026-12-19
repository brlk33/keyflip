#include <cstdio>
#include <cstdlib>
#include "../flip.h"
#include <cassert>
int main(){
 using namespace flip;
 assert(convert(L"лштщ")==L"kino");
 assert(convert(L"Ghbdtn, vbh!")==L"Привет, мир!");
 assert(convert(L"руддщ\nцщкдв 123 🙂")==L"hello\nworld 123 🙂");
 assert(convert(L"rjvgm.nth")==L"компьютер");
 assert(convert(L"Привет ghbdtn")==L"Ghbdtn привет");
 assert(convert(L"СЪЕШЬ ёж")==L"C}TIM `;");
 std::wstring x=L"до лштщ ";assert(x.substr(start(x))==L"лштщ ");
 assert(start(L"abc\n") == 4);
 Gesture g;g.shift(true,10);g.cancel();assert(!g.shift(false,40));
 g.shift(true,100);assert(!g.shift(false,120));g.shift(true,300);assert(g.shift(false,350));
 g.shift(true,700);g.shift(false,800);g.shift(true,1400);assert(!g.shift(false,1440));
}
#include "../smart.h"
struct Cases {
 Cases(){
    flip::Recent r;
    auto check=[&](std::wstring input,std::wstring expected){
        auto e=r.plan(1,input);
        auto result=input.substr(0,input.size()-e.length)+e.output;
        if(result!=expected){fprintf(stderr,"case failed line input length %d, span %d\n",int(input.size()),int(e.length));abort();}
    };
    check(L"zqwf сдщгв",L"яйца cloud");
    check(L"открой zqwf сдщгв ",L"открой яйца cloud ");
    check(L"уже привет world",L"уже привет world");
    check(L"лштщ",L"kino");
    check(L"ghbdtn vbh!",L"привет мир!");
    check(L"проверка https://site/ghbdtn",L"проверка https://site/ghbdtn");
    r.remember(1,L"zqwf сдщгв",L"яйца cloud");
    check(L"яйца cloud",L"zqwf сдщгв");
    assert(r.plan(1,L"яйца cloud").undo);
    assert(!r.plan(2,L"яйца cloud").undo);
    assert(r.plan(1,L"hello мир",true).output==L"руддщ vbh");
 }
} cases;
