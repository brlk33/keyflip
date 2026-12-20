#pragma once
#include <string>
#include <string_view>
#include <algorithm>
#include <cstdint>
namespace flip {
constexpr size_t limit=16384;
struct Gesture {
    uint64_t down=0, first=0;
    void cancel(){first=down=0;}
    bool shift(bool pressed,uint64_t now){
        if(pressed){ if(down)cancel();else down=now;return false; }
        if(!down||now-down>480){cancel();return false;}
        bool done=first && down-first<=550;
        first=done?0:now;down=0;
        return done;
    }
};
inline bool ru(wchar_t c){return (c>=L'А'&&c<=L'я')||c==L'ё'||c==L'Ё';}
inline bool en(wchar_t c){return (c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z');}
inline bool space(wchar_t c){return c==L' '||c==L'\t'||c==0xa0;}
inline bool word(wchar_t c){return ru(c)||en(c)||std::wstring_view(L"[];',.`{}:\"<>~").find(c)!=std::wstring_view::npos;}
inline size_t start(const std::wstring &s){
    size_t i=s.size();
    while(i&&space(s[i-1]))--i;
    while(i&&std::wstring_view(L"!?…").find(s[i-1])!=std::wstring_view::npos)--i;
    while(i&&word(s[i-1]))--i;
    return i;
}
inline void convertInPlace(wchar_t *text,size_t size){
    static constexpr std::wstring_view a=L"qwertyuiop[]asdfghjkl;'zxcvbnm,.`QWERTYUIOP{}ASDFGHJKL:\"ZXCVBNM<>~";
    static constexpr std::wstring_view b=L"йцукенгшщзхъфывапролджэячсмитьбюёЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮЁ";
    static_assert(a.size()==b.size());
    for(size_t i=0;i<size;){
        if(!word(text[i])){++i;continue;}
        size_t end=i;
        bool latin=false;
        while(end<size&&word(text[end])){latin|=en(text[end]);++end;}
        for(size_t j=i;j<end;++j){
            auto c=text[j];auto p=b.find(c);
            if(p!=b.npos){text[j]=a[p];continue;}
            if(!latin)continue;
            if(j+1==end&&end<size&&(c==L','||c==L'.')&&(space(text[end])||text[end]==L'\n'))continue;
            p=a.find(c);if(p!=a.npos)text[j]=b[p];
        }
        i=end;
    }
}
inline std::wstring convert(std::wstring text){
    convertInPlace(text.data(),text.size());
    return text;
}
inline bool targetRussian(const std::wstring &s){
    for(auto i=s.rbegin();i!=s.rend();++i)if(ru(*i)||en(*i))return ru(*i);
    return false;
}
}
