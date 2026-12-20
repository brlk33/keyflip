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
inline bool containsWordHash(uint32_t hash,const uint16_t *offsets,const unsigned char *suffixes){
    const unsigned bucket=hash>>24, key=hash&0xffffff;
    unsigned lo=offsets[bucket],hi=offsets[bucket+1];
    while(lo<hi){
        const unsigned mid=lo+(hi-lo)/2;
        const auto *p=suffixes+3*mid;
        const unsigned value=unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16);
        if(value==key)return true;
        if(value<key)lo=mid+1;
        else hi=mid;
    }
    return false;
}
struct Quality {bool known; double score;};
template<unsigned N>
inline unsigned char scoreAt(const uint16_t *rows,const unsigned char *scores,unsigned state,unsigned next){
    const unsigned row=rows[state];
    if(row==0xffff)return 0;
    if(row&0x8000)return scores[(row&0x7fff)+next];
    const auto *p=scores+row;
    uint64_t mask=uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
    if constexpr(N>32)mask|=uint64_t(p[4])<<32;
    const uint64_t bit=uint64_t(1)<<next;
    if(!(mask&bit))return 0;
    // Rank of this column among occupied columns, portable without POPCNT.
    uint64_t x=mask&(bit-1);
    x-=(x>>1)&0x5555555555555555ULL;
    x=(x&0x3333333333333333ULL)+((x>>2)&0x3333333333333333ULL);
    x=(x+(x>>4))&0x0f0f0f0f0f0f0f0fULL;
    return p[(N+7)/8+((x*0x0101010101010101ULL)>>56)];
}
template<unsigned N>
inline Quality qualityImpl(std::wstring_view s,const uint16_t *rows,const unsigned char *scores){
    constexpr bool rus=N==34;
    unsigned state=0; double score=0;
    uint32_t hash=2166136261u;
    for(auto c:s){
        if(c>=L'A'&&c<=L'Z')c+=32;
        if(c>=L'А'&&c<=L'Я')c+=32;
        if(c==L'Ё')c=L'ё';
        if(rus?!ru(c):!en(c))return {false,0};
        hash=(hash^uint32_t(c))*16777619u;
        unsigned next=c==L'ё'?33:c-(rus?L'а':L'a')+1;
        if(state)score+=scoreAt<N>(rows,scores,state,next);
        state=(state%N)*N+next;
    }
    score+=scoreAt<N>(rows,scores,state,0);
    bool known=rus?containsWordHash(hash,ruWordOffsets,ruWordSuffixes):
                   containsWordHash(hash,enWordOffsets,enWordSuffixes);
    return {known,score/s.size()};
}
inline Quality quality(std::wstring_view s){
    if(s.empty())return {false,0};
    if(ru(s.front()))return qualityImpl<34>(s,ruScoreRows,ruScores);
    return qualityImpl<27>(s,enScoreRows,enScores);
}
enum class Guess {keep,change,unsure};
inline Guess guess(size_t length,Quality from,Quality to){
    if(from.known)return Guess::keep;
    if(to.known&&length>=2)return Guess::change;
    if(length>=4&&to.score>from.score+18&&to.score>=29)return Guess::change;
    if(from.score>to.score+12)return Guess::keep;
    return Guess::unsure;
}
struct Edit {
    size_t length=0;
    std::wstring output;
    bool undo=false;
    // -1: infer from output; 0/1: Latin/Cyrillic, excluding unchanged suffix.
    int target=-1;
    bool russian() const { return target<0?targetRussian(output):target==1; }
};
// The explicit gesture scans a bounded area, without retaining typed text.
inline constexpr size_t smartSpan=128;
inline constexpr size_t smartTokenSpan=64;
inline constexpr size_t smartTokenLimit=16;
struct Token {
    size_t begin,length;
    int language; // 0: Latin, 1: Cyrillic
    Guess decision;
    bool anchor;
};
inline bool protectedToken(std::wstring_view s){
    if(s.empty()||s.front()==L'@'||s.front()==L'#'||s.find_first_of(L"/\\@_=0123456789")!=s.npos)
        return true;
    const auto dot=s.find(L'.');
    if(dot!=s.npos&&dot>0&&std::all_of(s.begin(),s.begin()+dot,en)){
        const auto ext=s.substr(dot+1);
        for(auto domain:{L"com",L"org",L"net",L"edu",L"gov",L"ru",L"io",L"art",L"рф"})
            if(ext==domain||(ext.size()>0&&ext.back()==L'.'&&ext.substr(0,ext.size()-1)==domain))return true;
    }
    return false;
}
inline Token analyzeToken(std::wstring_view token,size_t pos){
    Token hit{pos,token.size(),-1,Guess::keep,false};
    // Keep an ordinary sentence terminator if it follows a recognizable
    // word, but do not strip a punctuation key inside a mistyped word.
    while(!token.empty()&&std::wstring_view(L"!?…").find(token.back())!=std::wstring_view::npos)
        token.remove_suffix(1);
    if(token.empty()||protectedToken(token)||
       !std::all_of(token.begin(),token.end(),word))return hit;
    const bool latin=std::any_of(token.begin(),token.end(),en);
    const bool russian=std::any_of(token.begin(),token.end(),ru);
    if(latin==russian)return hit;
    hit.language=russian?1:0;
    // scanRange has already bounded the token. Check both layouts without
    // allocating owning strings for each suffix candidate.
    wchar_t converted[smartTokenSpan];
    const auto flippedQuality=[&](std::wstring_view sample){
        std::copy(sample.begin(),sample.end(),converted);
        convertInPlace(converted,sample.size());
        return quality(std::wstring_view(converted,sample.size()));
    };
    auto evidence=token, shaped=std::wstring_view{};
    bool recognized=false;
    Quality from{},to{},fullFrom{},fullTo{},shapedFrom{},shapedTo{};
    for(;;){
        from=quality(evidence);
        to=flippedQuality(evidence);
        recognized=from.known||to.known;
        if(evidence.size()==token.size()){
            fullFrom=from;
            fullTo=to;
        }else if(!recognized&&shaped.empty()&&evidence.size()>=5&&
                 token.substr(evidence.size()).find_first_not_of(L",.")==std::wstring_view::npos){
            // Punctuation can hide evidence from the trigram model. When
            // neither form is in the index, compare the shapes without it.
            const bool keep=from.score>=42&&from.score>to.score+18&&from.score>fullTo.score+8;
            // Latin comma/period might actually be Russian б/ю. Keep a
            // plausible final letter unless the shortened form scores better.
            const bool change=to.score>=42&&to.score>from.score+18&&
                (russian||(token.size()==evidence.size()+1&&to.score>=fullTo.score+4));
            if(keep||change){
                shaped=evidence;
                shapedFrom=from;
                shapedTo=to;
            }
        }
        if(recognized||evidence.empty()||
           std::wstring_view(L",.:;").find(evidence.back())==std::wstring_view::npos)break;
        evidence.remove_suffix(1);
    }
    const auto suffix=token.substr(evidence.size());
    if(recognized&&(russian||suffix.find_first_of(L":;")==std::wstring_view::npos))token=evidence;
    if(!recognized){
        if(!shaped.empty()){
            token=shaped;
            from=shapedFrom;
            to=shapedTo;
        }else {
            from=fullFrom;
            to=fullTo;
        }
    }
    const auto &sample=recognized?evidence:token;
    hit.length=token.size();
    hit.decision=sample.empty()||(!std::any_of(sample.begin(),sample.end(),en)&&
        !std::any_of(sample.begin(),sample.end(),ru))?Guess::keep:guess(sample.size(),from,to);
    const auto letters=std::count_if(sample.begin(),sample.end(),[&](wchar_t c){return russian?ru(c):en(c);});
    hit.anchor=hit.decision==Guess::change&&(letters>=4||(letters>=3&&to.known));
    return hit;
}
inline Edit scanRange(const std::wstring &s){
    size_t end=s.size(), floor=end>smartSpan?end-smartSpan:0;
    const std::wstring_view view(s);
    Token tokens[smartTokenLimit];
    size_t count=0;
    while(end>floor&&count<smartTokenLimit){
        while(end>floor&&space(s[end-1]))--end;
        size_t pos=end;
        while(pos>floor&&!space(s[pos-1])&&s[pos-1]!=L'\n'&&s[pos-1]!=L'\r')--pos;
        if(pos==end)break;
        if(pos==floor&&pos&&!space(s[pos-1])&&s[pos-1]!=L'\n'&&s[pos-1]!=L'\r')break;
        if(end-pos>smartTokenSpan)break;
        tokens[count++]=analyzeToken(view.substr(pos,end-pos),pos);
        end=pos;
    }
    unsigned changed=0;
    static_assert(smartTokenLimit<=32);
    size_t left=s.size();
    int target=-1;
    for(size_t i=0;i<count;){
        const auto &last=tokens[i];
        if(last.decision!=Guess::change){++i;continue;}
        size_t stop=i+1;
        bool anchor=last.anchor;
        while(stop<count&&tokens[stop].decision==Guess::change&&tokens[stop].language==last.language){
            anchor|=tokens[stop].anchor;
            ++stop;
        }
        // A short standalone match is safe at the caret (explicit gesture),
        // but an embedded one needs a longer neighbor in the same layout.
        if(anchor||i==0){
            if(target<0)target=1-last.language;
            for(size_t j=i;j<stop;++j){
                changed|=1u<<j;
                left=tokens[j].begin;
            }
        }
        i=stop;
    }
    if(changed){
        auto out=s.substr(left);
        for(size_t j=0;j<count;++j)if(changed&(1u<<j)){
            const auto &t=tokens[j];
            convertInPlace(out.data()+(t.begin-left),t.length);
        }
        return {s.size()-left,std::move(out),false,target};
    }
    // Preserve the explicit single-token fallback for unknown words.
    if(count){
        const auto &t=tokens[0];
        if(t.decision==Guess::unsure){
            auto out=s.substr(t.begin);
            convertInPlace(out.data(),t.length);
            return {s.size()-t.begin,std::move(out),false,1-t.language};
        }
    }
    return {};
}
struct Recent {
    size_t length=0;
    uint32_t hash=0;
    uintptr_t owner=0;
    std::vector<std::pair<size_t,wchar_t>> corrections;
    void remember(uintptr_t id,const std::wstring &original,const std::wstring &result){
        corrections.clear();
        // Undo is defined for layout changes, which preserve the unit count.
        if(original.size()!=result.size()){
            owner=0;length=0;hash=0;
            return;
        }
        owner=id;length=result.size();hash=fingerprint(result);
        auto inverse=convert(result);
        for(size_t i=0;i<original.size();i++)
            if(original[i]!=inverse[i])corrections.emplace_back(i,original[i]);
    }
    Edit plan(uintptr_t id,const std::wstring &s,bool selected=false)const{
        if(owner==id&&length&&length<=s.size()&&(!selected||length==s.size())){
            auto part=std::wstring_view(s).substr(s.size()-length);
            if(fingerprint(part)==hash){
                std::wstring original(part);
                convertInPlace(original.data(),original.size());
                for(const auto &p:corrections)original[p.first]=p.second;
                return {length,std::move(original),true};
            }
        }
        if(selected)return {s.size(),convert(s)};
        return scanRange(s);
    }
};
}
