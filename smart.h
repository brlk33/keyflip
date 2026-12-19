#pragma once
#include "flip.h"
#include <iterator>
#include <vector>
#include <utility>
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
struct Edit {size_t length=0;std::wstring output;bool undo=false;};
struct Recent {
    size_t length=0;
    uint32_t hash=0;
    uintptr_t owner=0;
    std::vector<std::pair<size_t,wchar_t>> corrections;
    void remember(uintptr_t id,const std::wstring &original,const std::wstring &result){
        owner=id;length=result.size();hash=fingerprint(result);
        corrections.clear();
        auto inverse=convert(result);
        for(size_t i=0;i<original.size();i++)
            if(original[i]!=inverse[i])corrections.emplace_back(i,original[i]);
    }
    Edit plan(uintptr_t id,const std::wstring &s,bool selected=false)const{
        if(owner==id&&length&&length<=s.size()&&(!selected||length==s.size())){
            auto part=s.substr(s.size()-length);
            if(fingerprint(part)==hash){
                auto original=convert(part);
                for(auto p:corrections)original[p.first]=p.second;
                return {length,original,true};
            }
        }
        if(selected)return {s.size(),convert(s)};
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
