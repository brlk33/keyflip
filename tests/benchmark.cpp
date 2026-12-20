#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include "../smart.h"
int main(){
    std::mt19937 rng(761815);
    const wchar_t* words[]={L"ghbdtn",L"dtplt",L"привет",L"мир",L"руддщ",L"сдщгв",L"ля",L"'.,",L"g:",L"quety:",L"сегодня",L"когда",L"чат",L"ascii",L"example.com",L"123аб",L"j,yjdb",L"[];',",L"…",L"a",L"п"};
    const wchar_t* suffix[]={L" ",L"  ",L"!? ",L",. ",L": ",L"\n",L". ",L"\t"};
    std::vector<std::wstring> lines;
    for(int i=0;i<2400;++i){
        std::wstring s;
        const unsigned n=1+rng()%17;
        for(unsigned j=0;j<n;++j){s+=words[rng()%std::size(words)];s+=suffix[rng()%std::size(suffix)];}
        lines.push_back(s);
    }
    const auto start=std::chrono::steady_clock::now();
    uint64_t acc=0;
    for(int round=0;round<150;++round)for(const auto &s:lines){
        auto e=flip::scanRange(s);
        acc=(acc^(e.length+e.target+flip::fingerprint(e.output)))*0x100000001b3ULL;
    }
    const double sec=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    printf("fingerprint %016llx, elapsed %.4f s\n",(unsigned long long)acc,sec);
}
