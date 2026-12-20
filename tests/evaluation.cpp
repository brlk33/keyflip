// Run without arguments for validation. dev1, dev2, dev3 are exploratory sets.
// Compile against any revision with clang++ -std=c++17 -I<root> tests/evaluation.cpp
#include "smart.h"
#include <clocale>
#include <cstdio>
#include <sstream>
using namespace std;

struct Counts {
    int total=0, wrong=0, skipped=0;
    void test(const wstring &input,const wstring &expected) {
        auto edit=flip::scanRange(input);
        auto actual=input.substr(0,input.size()-edit.length)+edit.output;
        ++total;
        if(actual==expected)return;
        ++wrong;
        if(input==actual)++skipped;
        printf("  %ls -> %ls (expected %ls)\n",input.c_str(),actual.c_str(),expected.c_str());
    }
    void report(const char *label)const{printf("%s: %d / %d errors (%d unchanged)\n",label,wrong,total,skipped);}
};

int main(int argc,char **argv){
    const string_view dataset=argc==1?"validation":argv[1];
    if(dataset!="validation"&&dataset!="dev1"&&dataset!="dev2"&&dataset!="dev3")return 2;
    setlocale(LC_ALL,"");
    const wchar_t *development[]={
        L"киноведческий раскадровщица неуступчивостью переозвучивали неотсмотренный затонировала пересоберём отзеркаливать подкастеры субтитрирование",
        L"кринжовый завайбились рофлишь перепощу стримишь запостили забанили распакую спойлерить зарендерил",
        L"Анфиса Ярослава Светозар Набоков Новосибирск Щербакова Азамат Людмила Марат Третьяков",
        L"монтажка склейками трекингом расфокусировка кроссфейд стабилизатором рендерил цветокоррекцией таймкод мультикамерный",
        L"translucency daydreamers misalignment outsmarting varnished cybernetics unrehearsed nightingale aftershocks unremarkably",
        L"doomscrolling livestreamers ghosting flexing yeeted trollish chillin cringe reposted memeable",
        L"Winona Javier Dijkstra Beverly Nashville Bengaluru Patricia Rafael Kendrick Zelda",
        L"keyframing scrubbing crossfades retiming rotoscoped multicam oversampling playheads waveforms letterboxing"
    };
    const wchar_t *holdout[]={
        L"звукорежиссёрский книгоиздательство головокружительная высокогорье рассыпчатость заиндевевший незатейливо петроглифы предрассветных бесшумную",
        L"зашкварный мемасики шаришь заценим зарепостили лайкнули токсичность донатить отписался забайтила",
        L"Ксения Василиса Иннокентий Руслан Эльвира Лермонтов Флоренция Ижевск Мурманск Енисей",
        L"катавей цветокор размытием озвучку синхронизирую аудиодорожка оцифровка фотопробы видеоряд светотеневой",
        L"frostbound songbirds disambiguation bewilderingly waterproofing starstruck woodwinds glassblower meadowsweet tributaries",
        L"lurking unfriend reposting sidequest lowkey trendsetter speedrunning fanboying shipper livestreaming",
        L"Charlotte Jefferson Montreal Singapore Blaise Taylor Astrid Helena Manchester Brianna",
        L"deinterlacing remuxing matchmoving grading subtitles compositing dissolves viewfinder upscaling matte"
    };
    const wchar_t *holdoutFinal[]={
        L"изобретательность флюорография прищурившись аэродинамический расхолаживать безветренную закономерностями мимолётный прикосновением наперекор",
        L"зафорсили хейтеры разлогиниться фоткаю прокачался залипать постирония крашнулись спамеры хайпануть",
        L"Валентина Святослав Платон Евгения Андреев Дмитрий Галина Краснодар Кемерово Стокгольм",
        L"шумоподавление отрендеренный мультикам синхронизировали перекадрировать кинокамеру вейвформы видеоклип маскирование раскадровке",
        L"backlighting unrepeatable quicksilver snowdrifts typewriters overachieving circumnavigation rattlesnake skylines unboxing",
        L"unfollow clickbait oversharing speedrun lurkers fandom binging memes vlogging streamers",
        L"Melanie Caspian Tobias Gwendolyn Rembrandt Rotterdam Glasgow Lisbon Freya Donovan",
        L"timelines resampling compositors tracking footage mezzanine subtitling transcode animatics renderers"
    };
    const wchar_t *validation[]={
        L"растворимость шелестящий многозадачность нераскрывшийся высоковольтный одуванчика окрестностями невесомую удивляюсь насыщенность",
        L"запушили вайбовый чатик зависнуть донатеры залетело шутейки загуглил лайкаю пересылаю",
        L"Кристина Эдуард Фёдор Жуков Афанасий Маргарита Одесса Тбилиси Сочи Таллин",
        L"подрезка видеомонтаж светокоррекция склеиваю закадровый футажи синхронизации дублирование композер саундтрек",
        L"midwinter windblown hallucination impersonators biodegradable microscopes blackberries origami wilderness sedimentary",
        L"scrolling unsubscribed lurker retweets selfies influencer multitasking prankster trolling followers",
        L"Morgan Florian George Veronica Victoria Greta Vancouver Adelaide Utrecht Edinburgh",
        L"layers motionless interpolation rotoscoping trackpad shutter looping keyframes chromatic vectorscope"
    };
    const auto &terms=dataset=="validation"?validation:dataset=="dev3"?holdoutFinal:dataset=="dev2"?holdout:development;
    Counts keep,miss,context,other;
    int unseen=0;
    for(auto line:terms){
        wistringstream stream(line);
        wstring word;
        while(stream>>word){
            if(!flip::quality(word).known)++unseen;
            // Physical mapping of alphabetic terms, including punctuation keys.
            const wstring keys=L"qwertyuiop[]asdfghjkl;'zxcvbnm,.`QWERTYUIOP{}ASDFGHJKL:\"ZXCVBNM<>~";
            const wstring letters=L"йцукенгшщзхъфывапролджэячсмитьбюёЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮЁ";
            wstring wrong;
            for(wchar_t c:word){
                auto index=keys.find(c);
                wrong+=index==wstring::npos?keys.at(letters.find(c)):letters.at(index);
            }
            for(auto suffix:{L"",L",",L"."}){
                keep.test(word+suffix,word+suffix);
                miss.test(wrong+suffix,word+suffix);
            }
            context.test(L"начало "+wrong+L", и "+word+L" конец",L"начало "+word+L", и "+word+L" конец");
        }
    }
    if(dataset=="dev1")for(auto token:{L"я",L"мы",L"он",L"то",L"ну",L"ок",L"на",L"да",L"же",L"ли",L"a",L"I",L"on",L"to",L"hi",L"ok",L"be",L"AI",L"UX",L"VR",
                    L"résumé",L"Zoë",L"São",L"café",L"🎬",L"ВИДЕО",L"RAW",L"DNG",L"H.265",L"VFX",L"HD",L"MP4",
                    L"https://example.dev/one",L"demo@editor.org",L"C:\\clips\\new",L"/var/tmp/a",L"scene.mov",L"draft.prproj",L"editor.dev",L"@timeline"}){
        keep.test(token,token);
        other.test(wstring(token)+L" ghbdtn",wstring(token)+L" привет");
    }
    if(dataset=="validation"){
        for(auto token:{L"ну",L"об",L"та",L"на",L"мы",L"ли",L"же",L"ах",L"за",L"ох",
                        L"me",L"on",L"go",L"is",L"ID",L"3D",L"CG",L"DV",L"PR",L"AE",
                        L"café",L"François",L"Łódź",L"áudio",L"🎛️",L"СТОП",L"RGB",L"HEVC",L"H.266",L"AV1",L"LUT",L"XML",
                        L"https://my.org/mix",L"tape@media.io",L"G:\\mix\\two",L"/srv/proxy",L"mix.mp4",L"title.psd",L"my.design",L"@loop"}){
            keep.test(token,token);
            other.test(wstring(token)+L" ghbdtn",wstring(token)+L" привет");
        }
        other.test(L"руддщ  📺\tтест ghbdtn",L"hello  📺\tтест привет");
        other.test(L"ghbdtn\nруддщ",L"ghbdtn\nhello");
        other.test(L"раз\r\nVJCRDF!",L"раз\r\nМОСКВА!");
    }else if(dataset=="dev3"){
        for(auto token:{L"ты",L"так",L"жд",L"да",L"ил",L"со",L"их",L"ей",L"но",L"мы",
                        L"at",L"by",L"as",L"of",L"IT",L"QA",L"CD",L"FX",L"DJ",L"IO",
                        L"crème",L"Chloë",L"Renée",L"étude",L"🪄",L"ВЫХОД",L"MOV",L"EXR",L"H.263",L"AAC",L"SFX",L"JPG",
                        L"https://example.net/z",L"audio@mix.art",L"F:\\mix\\one",L"/mnt/edit",L"intro.mp3",L"footage.mkv",L"mix.studio",L"@colour"}){
            keep.test(token,token);
            other.test(wstring(token)+L" vbh",wstring(token)+L" мир");
        }
        other.test(L"руддщ  🎧\tтест vbh",L"hello  🎧\tтест мир");
        other.test(L"ghbdtn\nцщкдв",L"ghbdtn\nworld");
        other.test(L"один\r\nGHBDTN!",L"один\r\nПРИВЕТ!");
    }else if(dataset=="dev2"){
        for(auto token:{L"ты",L"за",L"ей",L"по",L"бы",L"от",L"не",L"уж",L"он",L"из",
                        L"us",L"we",L"no",L"or",L"IF",L"EU",L"TV",L"AM",L"FM",L"OS",
                        L"München",L"naïve",L"José",L"éclair",L"🧑‍💻",L"ТИТРЫ",L"HDR",L"AVC",L"H.264",L"AIFF",L"FPS",L"PNG",
                        L"https://docs.io/abc",L"film@studio.io",L"D:\\mix\\two",L"/opt/cut",L"intro.wav",L"movie.aep",L"example.xyz",L"@edit"}){
            keep.test(token,token);
            other.test(wstring(token)+L" dtplt",wstring(token)+L" везде");
        }
        other.test(L"цщкдв  📷\tмир dtplt",L"world  📷\tмир везде");
        other.test(L"dtplt\nруддщ",L"dtplt\nhello");
        other.test(L"abc\r\nVJCRDF!",L"abc\r\nМОСКВА!");
    }else{
        other.test(L"руддщ\t🙂   мир\tghbdtn",L"hello\t🙂   мир\tпривет");
        other.test(L"руддщ\nghbdtn",L"руддщ\nпривет");
        other.test(L"раз\r\nGHBDTN!",L"раз\r\nПРИВЕТ!");
    }
    printf("outside index: %d / 80\n",unseen);
    keep.report("false edits");miss.report("missed or malformed");
    context.report("mixed");other.report("boundaries");
}
