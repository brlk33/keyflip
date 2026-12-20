// Fixed holdout, deliberately separate from regression / tuning cases.
// Compile against any revision with clang++ -std=c++17 -I<root> tests/evaluation.cpp
#include "smart.h"
#include <clocale>
#include <cstdio>
#include <sstream>
using namespace std;

struct Counts {
    int total=0, wrong=0;
    void test(const wstring &input,const wstring &expected) {
        auto edit=flip::scanRange(input);
        auto actual=input.substr(0,input.size()-edit.length)+edit.output;
        ++total;
        if(actual==expected)return;
        ++wrong;
        printf("  %ls -> %ls (expected %ls)\n",input.c_str(),actual.c_str(),expected.c_str());
    }
    void report(const char *label)const{printf("%s: %d / %d errors\n",label,wrong,total);}
};

int main(){
    setlocale(LC_ALL,"");
    const wchar_t *terms[]={
        L"киноведческий раскадровщица неуступчивостью переозвучивали неотсмотренный затонировала пересоберём отзеркаливать подкастеры субтитрирование",
        L"кринжовый завайбились рофлишь перепощу стримишь запостили забанили распакую спойлерить зарендерил",
        L"Анфиса Ярослава Светозар Набоков Новосибирск Щербакова Азамат Людмила Марат Третьяков",
        L"монтажка склейками трекингом расфокусировка кроссфейд стабилизатором рендерил цветокоррекцией таймкод мультикамерный",
        L"translucency daydreamers misalignment outsmarting varnished cybernetics unrehearsed nightingale aftershocks unremarkably",
        L"doomscrolling livestreamers ghosting flexing yeeted trollish chillin cringe reposted memeable",
        L"Winona Javier Dijkstra Beverly Nashville Bengaluru Patricia Rafael Kendrick Zelda",
        L"keyframing scrubbing crossfades retiming rotoscoped multicam oversampling playheads waveforms letterboxing"
    };
    Counts keep,miss,context,other;
    int unseen=0;
    for(auto line:terms){
        wistringstream stream(line);
        wstring word;
        while(stream>>word){
            if(!flip::quality(word).known)++unseen;
            // Physical mapping of alphabetic terms, including punctuation keys.
            const auto wrong=flip::convert(word);
            for(auto suffix:{L"",L",",L"."}){
                keep.test(word+suffix,word+suffix);
                miss.test(wrong+suffix,word+suffix);
            }
            context.test(L"начало "+wrong+L", и "+word+L" конец",L"начало "+word+L", и "+word+L" конец");
        }
    }
    for(auto token:{L"я",L"мы",L"он",L"то",L"ну",L"ок",L"на",L"да",L"же",L"ли",L"a",L"I",L"on",L"to",L"hi",L"ok",L"be",L"AI",L"UX",L"VR",
                    L"résumé",L"Zoë",L"São",L"café",L"🎬",L"ВИДЕО",L"RAW",L"DNG",L"H.265",L"VFX",L"HD",L"MP4",
                    L"https://example.dev/one",L"demo@editor.org",L"C:\\clips\\new",L"/var/tmp/a",L"scene.mov",L"draft.prproj",L"editor.dev",L"@timeline"}){
        keep.test(token,token);
        other.test(wstring(token)+L" ghbdtn",wstring(token)+L" привет");
    }
    other.test(L"руддщ\t🙂   мир\tghbdtn",L"hello\t🙂   мир\tпривет");
    other.test(L"руддщ\nghbdtn",L"руддщ\nпривет");
    other.test(L"раз\r\nGHBDTN!",L"раз\r\nПРИВЕТ!");
    printf("outside index: %d / 80\n",unseen);
    keep.report("false edits");miss.report("missed or malformed");
    context.report("mixed");other.report("boundaries");
}
