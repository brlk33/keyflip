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
def emit_words(lang, words):
    # The high byte is implied by its bucket.  A 16-bit index is sufficient
    # because the training pipeline keeps at most 16,000 words per language.
    offsets=[0]*257
    suffixes=[]
    for word in sorted(set(words)):
        offsets[(word>>24)+1]+=1
        suffixes.extend((word&255,(word>>8)&255,(word>>16)&255))
    for i in range(1,len(offsets)):offsets[i]+=offsets[i-1]
    assert offsets[-1]<=65535
    emit(lang+'WordOffsets',offsets,'uint16_t')
    emit(lang+'WordSuffixes',suffixes,'unsigned char')
def pack_scores(scores,n):
    packed=[]; offsets=[]; cache={}
    mask_bytes=(n+7)//8
    for b in range(0,len(scores),n):
        row=tuple(scores[b:b+n])
        if row not in cache:
            vals=[x for x in row if x]
            if not vals:
                offset=0xffff
            elif len(vals)+mask_bytes<n:
                mask=sum(1<<j for j,x in enumerate(row) if x)
                offset=len(packed)
                packed.extend(mask.to_bytes(mask_bytes,'little'))
                packed.extend(vals)
            else:
                offset=len(packed)|0x8000
                packed.extend(row)
            cache[row]=offset
        offsets.append(cache[row])
    assert len(packed)<0x7fff
    # Lossless round trip of every entry, independent of row deduplication.
    for begin,ref in enumerate(offsets):
        if ref==0xffff:
            decoded=[0]*n
        elif ref&0x8000:
            pos=ref&0x7fff
            decoded=packed[pos:pos+n]
        else:
            mask=int.from_bytes(bytes(packed[ref:ref+mask_bytes]),'little')
            i=ref+mask_bytes
            decoded=[]
            for j in range(n):
                present=bool(mask&(1<<j))
                decoded.append(packed[i] if present else 0)
                i+=present
        assert decoded==scores[begin*n:(begin+1)*n]
    return offsets,packed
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
        emit_words(lang,words[:16000])
        offsets,scores=pack_scores([round(10*math.log(1+x)) for x in counts],n)
        emit(lang+'ScoreRows',offsets,'uint16_t')
        emit(lang+'Scores',scores,'unsigned char')
