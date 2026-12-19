#pragma once
#include "flip.h"
#include <iterator>
#include <cmath>
namespace flip {
#include "model.h"
inline uint32_t fingerprint(std::wstring_view word){
    uint32_t h=2166136261u;
    for(auto c:word)h=(h^uint32_t(c))*16777619u;
    return h;
}
struct Quality {bool known; double score;};
inline Quality quality(std::wstring s){
    if(s.empty())return {false,0};
    bool rus=ru(s.front());
    unsigned n=rus?34:27;
    auto data=rus?ruChars:enChars;
    unsigned state=0; double score=0;
    for(auto &c:s){
        if(c>=L'A'&&c<=L'Z')c+=32;
        if(c>=L'А'&&c<=L'Я')c+=32;
        if(c==L'Ё')c=L'ё';
        if(rus?!ru(c):!en(c))return {false,0};
        unsigned next=c==L'ё'?33:c-(rus?L'а':L'a')+1;
        if(state)score+=data[state*n+next];
        state=(state%n)*n+next;
    }
    score+=data[state*n];
    auto hash=fingerprint(s);
    bool known=rus?std::binary_search(std::begin(ruWords),std::end(ruWords),hash):
                   std::binary_search(std::begin(enWords),std::end(enWords),hash);
    return {known,score/s.size()};
}
enum class Guess {keep,change,unsure};
inline Guess guess(const std::wstring &s){
    if(s.empty())return Guess::keep;
    bool a=false,b=false;
    for(auto c:s){a|=en(c);b|=ru(c);}
    if(a==b)return Guess::keep;
    auto from=quality(s),to=quality(convert(s));
    if(from.known&&to.known)return Guess::keep;
    if(from.known)return Guess::keep;
    if(to.known&&s.size()>=2)return Guess::change;
    if(s.size()>=4&&to.score>from.score+18&&to.score>=29)return Guess::change;
    if(from.score>to.score+12)return Guess::keep;
    return Guess::unsure;
}
struct Edit {size_t length=0;std::wstring output;};
struct Recent {
    uint64_t until=0;size_t length=0;uint32_t hash=0;uintptr_t owner=0;
    void remember(uintptr_t id,const std::wstring &s,uint64_t now){
        owner=id;until=now+7000;length=s.size();hash=fingerprint(s);
    }
    Edit plan(uintptr_t id,const std::wstring &s,uint64_t now,bool selected=false)const{
        if(selected)return {s.size(),convert(s)};
        if(owner==id&&now<until&&length&&length<=s.size()){
            auto part=s.substr(s.size()-length);
            if(fingerprint(part)==hash)return {length,convert(part)};
        }
        size_t end=s.size(),begin=end;
        while(end&&space(s[end-1]))--end;
        while(end&&std::wstring_view(L"!?…").find(s[end-1])!=std::wstring_view::npos)--end;
        const auto stop=end;
        for(int i=0;i<16&&end;i++){
            size_t pos=end;
            while(pos&&word(s[pos-1]))--pos;
            if(pos==end||end-pos>64)break;
            if(pos&&std::wstring_view(L"@/#_=0123456789").find(s[pos-1])!=std::wstring_view::npos)break;
            auto token=s.substr(pos,end-pos);
            auto g=guess(token);
            if(g==Guess::keep|| (g==Guess::unsure&&i))break;
            begin=pos;
            if(g==Guess::unsure||!pos||!space(s[pos-1]))break;
            end=pos;
            while(end&&space(s[end-1]))--end;
        }
        if(begin>=stop)return {};
        auto output=convert(s.substr(begin,stop-begin))+s.substr(stop);
        return {s.size()-begin,output};
    }
};
}
