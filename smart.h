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
    // Retain a weaker correction at the caret only, using the existing
    // confidence margin symmetrically. Never force a tie or a short acronym.
    if(length>=4&&to.score>=42&&to.score>from.score+12)return Guess::unsure;
    return Guess::keep;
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
    return s.empty()||s.front()==L'#'||s.find_first_of(L"/\\@_=0123456789")!=s.npos;
}
inline bool dottedName(std::wstring_view token){
    while(!token.empty()&&(token.back()==L','||token.back()==L'.'))token.remove_suffix(1);
    const auto dot=token.rfind(L'.');
    if(dot==token.npos||!dot||token.size()-dot<3)return false;
    return std::all_of(token.begin()+dot+1,token.end(),en)&&
           std::all_of(token.begin(),token.begin()+dot,[](wchar_t c){return en(c)||c==L'.'||c==L'-';});
}
// Compare the model's end markers directly, independent of word length.
// If both endings are plausible, prefer retaining the physical letter.
inline bool plausibleYuEnding(const wchar_t *stem,size_t length){
    auto index=[](wchar_t c)->unsigned{
        if(c>=L'А'&&c<=L'Я')c+=32;
        return c==L'ё'||c==L'Ё'?33:c-L'а'+1;
    };
    if(length<2||!ru(stem[length-2])||!ru(stem[length-1]))return false;
    auto endScore=[](unsigned first,unsigned second){
        return scoreAt<34>(ruScoreRows,ruScores,first*34+second,0);
    };
    const unsigned last=index(stem[length-1]);
    return endScore(last,index(L'ю'))+18>=endScore(index(stem[length-2]),last);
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
    if(token.size()>smartTokenSpan)return hit;
    auto from=quality(token);
    auto to=flippedQuality(token);
    // A period inside a Latin token can be the key for ю.
    if(latin&&dottedName(token)){
        // Do not mistake every ю for a file extension. Require strong
        // word evidence and an implausible Latin suffix for unknown words.
        auto body=token;
        while(!body.empty()&&(body.back()==L','||body.back()==L'.'))body.remove_suffix(1);
        const auto candidate=body.size()==token.size()?to:flippedQuality(body);
        const auto extension=body.substr(body.rfind(L'.')+1);
        if(!candidate.known&&guess(extension.size(),quality(extension),flippedQuality(extension))!=Guess::change)
            return hit;
    }
    auto sample=token;
    if(!from.known&&!to.known){
        auto stem=token;
        while(stem.size()>1&&std::wstring_view(L",.:;").find(stem.back())!=stem.npos){
            stem.remove_suffix(1);
            const auto source=quality(stem), target=flippedQuality(stem);
            const auto suffix=token.substr(stem.size());
            const bool punctuation=suffix.find_first_not_of(L",.")==suffix.npos;
            const bool indexed=source.known||target.known;
            // Keep the experiment's structural evidence. A final key may
            // complete a real word (б or ю), so compare both readings.
            const bool keep=source.score>=42&&source.score>target.score+18&&source.score>to.score+8;
            // With a strong full reading, a dot may be the last letter
            // of a verb or noun. Do not cut it off on a small average gain.
            const bool plausibleFinalYu=!russian&&suffix==L"."&&to.score>=42&&
                plausibleYuEnding(converted,stem.size());
            const bool change=target.score>=42&&target.score>source.score+18&&
                (russian||(!plausibleFinalYu&&suffix.size()==1&&target.score>=to.score+4));
            if(!indexed&&!(punctuation&&stem.size()>=5&&(keep||change)))continue;
            sample=stem;
            from=source;
            to=target;
            if(russian||punctuation)token=stem;
            break;
        }
    }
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
    if(count&&tokens[0].decision==Guess::unsure){
        const auto &last=tokens[0];
        auto out=s.substr(last.begin);
        convertInPlace(out.data(),last.length);
        return {s.size()-last.begin,std::move(out),false,1-last.language};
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
// A double Shift is an explicit request. Only expand to a smart phrase
// when it changes the word at the caret. Otherwise flip this word alone.
inline Edit manualPlan(const Recent &state, uintptr_t owner,
                             const std::wstring &text,bool selected,bool russian){
    auto edit=state.plan(owner,text,selected);
    if(edit.undo||(selected&&edit.output!=text))return edit;
    size_t end=text.size();
    while(end&&space(text[end-1]))--end;
    size_t begin=selected?0:end;
    if(!selected)
        while(begin&&!space(text[begin-1])&&text[begin-1]!=L'\n'&&text[begin-1]!=L'\r')--begin;
    if(begin==end)return {};
    if(!selected){
        const auto token=std::wstring_view(text).substr(begin,end-begin);
        const size_t span=text.size()-begin;
        if(edit.length>=span&&std::wstring_view(edit.output).substr(edit.length-span,token.size())!=token)
            return edit;
        // Don't interpret an address, path or handle as a single word.
        if(token.find_first_of(L"/\\@_#=")!=token.npos||dottedName(token))return {};
        if(span>smartSpan)return {};
    }
    auto part=text.substr(begin);
    auto output=part;
    size_t count=part.size();
    if(!selected){
        count=end-begin;
        while(count>1&&std::wstring_view(L",.:;!?…").find(part[count-1])!=std::wstring_view::npos)
            --count;
    }
    convertInPlace(output.data(),count);
    if(output==part&&!russian){
        constexpr std::wstring_view eng=L"[];',.`{}:\"<>~";
        constexpr std::wstring_view rus=L"хъжэбюёХЪЖЭБЮЁ";
        for(auto &c:output){
            auto pos=eng.find(c);
            if(pos!=eng.npos)c=rus[pos];
        }
    }
    return output==part?Edit{}:Edit{part.size(),output};
}
}
