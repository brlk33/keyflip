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
static void checkPackedWordIndex(){
    uint16_t offsets[257]{};
    // First/last buckets, an empty bucket, and adjacent hits in one bucket.
    for(unsigned i=1;i<=128;++i)offsets[i]=2;
    for(unsigned i=129;i<=255;++i)offsets[i]=3;
    offsets[256]=4;
    const unsigned char suffixes[]{0,0,0, 0x56,0x34,0x12, 0,0,0, 0xff,0xff,0xff};
    const auto has=[&](uint32_t key){return flip::containsWordHash(key,offsets,suffixes);};
    assert(has(0)&&has(0x00123456)&&has(0x80000000)&&has(0xffffffff));
    assert(!has(1)&&!has(0x00123457)&&!has(0x01000000)&&
           !has(0x7f000000)&&!has(0x80000001)&&!has(0xfffffffe));
}
static void checkPackedScoreRows(){
    const uint16_t rows[]{0,0xffff,0x8007};
    unsigned char scores[41]{1,0,0,0,2,91,37};
    scores[7+33]=108;
    assert(flip::scoreAt<34>(rows,scores,0,0)==91);
    assert(flip::scoreAt<34>(rows,scores,0,33)==37);
    assert(flip::scoreAt<34>(rows,scores,0,32)==0);
    assert(flip::scoreAt<34>(rows,scores,1,33)==0);
    assert(flip::scoreAt<34>(rows,scores,2,33)==108);
}
struct Cases {
 Cases(){
    checkPackedWordIndex();
    checkPackedScoreRows();
    flip::Recent r;
    auto check=[&](std::wstring input,std::wstring expected){
        auto e=r.plan(1,input);
        auto result=input.substr(0,input.size()-e.length)+e.output;
        if(result!=expected){fprintf(stderr,"case failed line input length %d, span %d\n",int(input.size()),int(e.length));abort();}
    };
    const auto atCaret=[&](const std::wstring &input,const std::wstring &expected,bool russian=false){
        auto e=flip::manualPlan(r,1,input,false,russian);
        assert(input.substr(0,input.size()-e.length)+e.output==expected);
    };
    assert(!r.plan(1,L"Z").length); // The old Windows route did nothing.
    atCaret(L"Z",L"Я");
    atCaret(L"Я",L"Z",true);
    atCaret(L"keep SDK!  ",L"keep ЫВЛ!  ");
    atCaret(L"keep xyz123",L"keep чня123");
    atCaret(L"keep rjvgm.nth",L"keep компьютер");
    atCaret(L"ghbdtn vbh",L"привет мир");
    atCaret(L"keep https://site/ghbdtn",L"keep https://site/ghbdtn");
    atCaret(L"keep support@example.com",L"keep support@example.com");
    atCaret(L"keep title.psd",L"keep title.psd");
    atCaret(L"keep 123",L"keep 123");
    atCaret(L"keep\n",L"keep\n");
    atCaret(std::wstring(129,L'z'),std::wstring(129,L'z'));
    check(L"zqwf сдщгв",L"яйца cloud");
    check(L"открой zqwf сдщгв ",L"открой яйца cloud ");
    check(L"уже привет world",L"уже привет world");
    check(L"лштщ",L"kino");
    check(L"ghbdtn vbh!",L"привет мир!");
    check(L"проверка https://site/ghbdtn",L"проверка https://site/ghbdtn");
    check(L"сначала j,yjdb yf нашем сайте",L"сначала обнови на нашем сайте");
    check(L"потом j,yjdb yf яйца клауде и везде",L"потом обнови на яйца клауде и везде");
    check(L"сначала j,yjdb yf нашем сайте и dtplt",L"сначала обнови на нашем сайте и везде");
    check(L"j,yjdb yf русском и dtplt   ",L"обнови на русском и везде   ");
    check(L"ghbdtn: сегодня dtplt!",L"приветЖ сегодня везде!");
    check(L"ghbdtn, мир и dtplt.",L"привет, мир и везде.");
    check(L"руддщ привет ghbdtn",L"hello привет привет");
    check(L"j,yjdb yf\nнормальный текст",L"j,yjdb yf\nнормальный текст");
    check(L"ghbdtn "+std::wstring(140,L'я')+L" dtplt",L"ghbdtn "+std::wstring(140,L'я')+L" везде");
    check(L"открой support@example.com github.com и dtplt",L"открой support@example.com github.com и везде");
    check(L"ghbdtn vbh please",L"привет мир please");
    check(L"привет мир and hello",L"привет мир and hello");
    // These terms and their wrong-layout variants are outside the compact
    // word index: the decision comes from letter combinations, not names.
    const std::wstring rare[]{L"перескриншотить",L"дорефакторить",L"яйцесклейка",
                             L"rerigging",L"unprecomposed",L"clipmorphing"};
    for(const auto &term:rare){
        const auto mistyped=flip::convert(term);
        assert(!flip::quality(term).known&&!flip::quality(mistyped).known);
        check(L"start "+mistyped+L", end",L"start "+term+L", end");
        check(L"start "+term+L",",L"start "+term+L",");
    }
    const std::wstring finalLetter[]{L"фотоклуб",L"звукоклуб",L"перелинковываю",L"фоткаю",L"флюорография"};
    for(const auto &term:finalLetter)
        check(L"start "+flip::convert(term)+L" end",L"start "+term+L" end");
    check(L"start гтзкусщьзщыув. end",L"start unprecomposed. end");
    check(L"support@example.com, @clipmorphing",L"support@example.com, @clipmorphing");
    check(L"gthtcrhbyijnbnm,",L"перескриншотить,");
    check(L"j,yjdb yf нашем сайте и dtplt",L"обнови на нашем сайте и везде");
    check(L"ghbdtn.dev dtplt",L"ghbdtn.dev везде");
    check(L"SDK",L"SDK");
    check(L"rjvgm.nth",L"компьютер");
    check(L"ghbdtn 📽️ Zoë dtplt",L"привет 📽️ Zoë везде");
    check(L"clipmorphing, ghbdtn",L"clipmorphing, привет");
    check(L"ghbdtn и gthtcrhbyijnbnm, потом dtplt!",L"привет и перескриншотить, потом везде!");
    check(L"ghbdtn Анна, https://example.dev/a q@b.ru /tmp/x dtplt",L"привет Анна, https://example.dev/a q@b.ru /tmp/x везде");
    assert(r.plan(1,L"SDK",true).output==L"ЫВЛ");
    check(L"выбери git status сейчас",L"выбери git status сейчас");
    check(L"открой https://site/ghbdtn потом",L"открой https://site/ghbdtn потом");
    // No change for a long prefix; preserve both token and scan boundaries.
    const std::wstring prefix(600,L'!');
    check(prefix+L" привет мир ",prefix+L" привет мир ");
    check(prefix+L" ghbdtn привет dtplt  ",prefix+L" привет привет везде  ");
    const std::wstring fillers=L"а а а а а а а а а а а а а а а ";
    check(L"ghbdtn "+fillers,L"привет "+fillers);
    check(L"ghbdtn "+fillers+L"а ",L"ghbdtn "+fillers+L"а ");
    const std::wstring longToken(65,L'я');
    check(L"ghbdtn "+longToken+L" dtplt",L"ghbdtn "+longToken+L" везде");
    auto both=r.plan(1,L"j,yjdb yf нашем сайте и dtplt!");
    assert(both.russian());
    r.remember(1,L"j,yjdb yf нашем сайте и dtplt!",both.output);
    check(L"обнови на нашем сайте и везде!",L"j,yjdb yf нашем сайте и dtplt!");
    r={};
    assert(r.plan(1,L"ghbdtn vbh please").russian());
    auto middle=r.plan(1,L"j,yjdb yf нашем сайте");
    r.remember(1,L"j,yjdb yf нашем сайте",middle.output);
    check(L"обнови на нашем сайте",L"j,yjdb yf нашем сайте");
    assert(r.plan(1,L"обнови на нашем сайте").undo);
    r={};
    r.remember(1,L"zqwf сдщгв",L"яйца cloud");
    check(L"яйца cloud",L"zqwf сдщгв");
    assert(r.plan(1,L"яйца cloud").undo);
    assert(!r.plan(2,L"яйца cloud").undo);
    const std::wstring selection=std::wstring(flip::limit-2,L'x')+L"яц";
    auto converted=r.plan(1,selection,true);
    r.remember(1,selection,converted.output);
    auto undone=r.plan(1,converted.output,true);
    assert(undone.undo&&undone.length==selection.size()&&undone.output==selection);
    assert(!r.plan(1,L"wrong "+converted.output,true).undo);
    auto suffixUndo=r.plan(1,L"keep "+converted.output);
    assert(suffixUndo.undo&&suffixUndo.length==selection.size()&&suffixUndo.output==selection);
    r.remember(1,L"longer",L"x");
    assert(!r.length&&!r.plan(1,converted.output,true).undo);
    assert(r.plan(1,L"hello мир",true).output==L"руддщ vbh");
 }
} cases;
