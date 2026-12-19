"""Generate compact offline rank and character trigram tables. See DATA.md."""
from pathlib import Path
import math,collections,hashlib,urllib.request
base='https://raw.githubusercontent.com/hermitdave/FrequencyWords/525f9b560de45753a5ea01069454e72e9aa541c6/content/2018/'
def hashword(word):
    h=2166136261
    for ch in word:h=((h^ord(ch))*16777619)&0xffffffff
    return h
def emit(name,data,kind):
    print('inline constexpr '+kind+' '+name+'[]={',file=out)
    for i in range(0,len(data),32):print(','.join(map(str,data[i:i+32]))+',',file=out)
    print('};',file=out)
Path('out').mkdir(exist_ok=True)
with open('model.h','w') as out:
    print('// FrequencyWords 2018, adapted under CC BY-SA 4.0. See DATA.md.',file=out)
    for lang,letters,checksum in [
        ('en','abcdefghijklmnopqrstuvwxyz','5351ff405b1126ef555791dd4d9798a48e3e9a501a9fc481a9da957752cfb458'),
        ('ru','абвгдежзийклмнопрстуфхцчшщъыьэюяё','6095f507cc167488ec66ada5a85ac50433503a08ad24a07c6eabdf54352c4e7f')]:
        path=Path('out/'+lang+'.txt')
        if not path.exists():urllib.request.urlretrieve(base+lang+'/'+lang+'_50k.txt',path)
        assert hashlib.sha256(path.read_bytes()).hexdigest()==checksum
        n=len(letters)+1
        counts=[0]*(n**3)
        words=[]
        for line in path.read_text(encoding='utf8').splitlines():
            word,count=line.rsplit(' ',1)
            if set(word)-set(letters):continue
            words.append(hashword(word))
            seq=[0]+[1+letters.index(c) for c in word]+[0]
            for a,b,c in zip(seq,seq[1:],seq[2:]):
                counts[(a*n+b)*n+c]+=int(count)**.4
        emit(lang+'Words',sorted(set(words[:16000])),'uint32_t')
        emit(lang+'Chars',[round(10*math.log(1+x)) for x in counts],'unsigned char')
