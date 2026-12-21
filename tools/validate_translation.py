# Usage: validate_translation.py <exported dialogues.txt> <translated dialogues file>
# Checks tags, line counts, line widths and non-ASCII characters of a translation file.
import re,sys,collections
def load(p):
    L=open(p,encoding='utf-8').read().split('\n');out={};i=0;cur=None
    while i<len(L):
        m=re.match(r'#([0-9A-F]{8}) maps=(.*)',L[i])
        if m:
            i+=1;o=[]
            while L[i]!='=':o.append(L[i]);i+=1
            i+=1;t=[]
            while i<len(L) and not L[i].startswith('#') and not(L[i]=='' and (i+1>=len(L) or L[i+1].startswith('#') or L[i+1]=='')):
                t.append(L[i]);i+=1
            out[m.group(1)]=(o,t)
        else:i+=1
    return out
orig=load(sys.argv[1]);tr=load(sys.argv[2])
tag=re.compile(r'\{[A-Z0-9_]+:[0-9A-F]+\}|<[0-9A-F]{4}>')
acc=collections.Counter();issues=collections.defaultdict(list)
for k,(o,t) in tr.items():
    if k not in orig: issues['unknown id'].append(k);continue
    if orig[k][0]!=o: issues['original text changed'].append(k)
    if not t or t==['']:continue
    if collections.Counter(tag.findall('\n'.join(o)))!=collections.Counter(tag.findall('\n'.join(t))):
        issues['tags differ'].append(k)
    if len(t)>len(o)+0: issues['more lines than original'].append(k)
    w=max(len(tag.sub('X',x)) for x in o)
    for x in t:
        if len(tag.sub('X',x))>w+4 : issues['line much wider than original'].append(k);break
    for ch in '\n'.join(t):
        if ord(ch)>127: acc[ch]+=1
print('entries in file:',len(tr),'of',len(orig),'| translated:',sum(1 for o,t in tr.values() if t and t!=['']))
print('missing ids (not in this part):',len(set(orig)-set(tr)))
for k,v in issues.items(): print(k,len(v),v[:8])
print('non-ASCII chars:',dict(acc))
