import re,json,os,sys
root='/home/claude/blastwright/soh'
num=r'(-?[\d.]+(?:e-?\d+)?)f?'
P=[('t',re.compile(r'\bGdfTune\("([^"]+)",\s*'+num+r'\s*\)')),
   ('a',re.compile(r'\bGdfTuneAt\("([^"]+)",\s*(\d+),\s*'+num+r'\s*\)')),
   ('r',re.compile(r'\bTune\("([^"]+)",\s*'+num+r',\s*(-?\d+),\s*(-?\d+)\s*\)')),
   ('v',re.compile(r'\bTuneVec\("([^"]+)",\s*'+num+r',\s*'+num+r',\s*'+num+r'\s*\)'))]
D={}
for dp,_,fs in os.walk(root):
    for f in fs:
        if not f.endswith(('.c','.cpp','.h','.inc')): continue
        p=os.path.join(dp,f)
        try: s=open(p,encoding='utf-8',errors='ignore').read()
        except: continue
        if 'Tune' not in s: continue
        for kind,rx in P:
            for m in rx.finditer(s):
                k=m.group(1); e=D.setdefault(k,{'file':f})
                if kind=='t': e.setdefault('def',float(m.group(2)))
                elif kind=='r': e.setdefault('def',float(m.group(2))); e['lo']=int(m.group(3)); e['hi']=int(m.group(4))
                elif kind=='a':
                    a=e.setdefault('arr',{}); a.setdefault(int(m.group(2)),float(m.group(3)))
                else:
                    e['arr']={0:float(m.group(2)),1:float(m.group(3)),2:float(m.group(4))}
out={}
for k,e in D.items():
    o={'file':e['file']}
    if 'arr' in e:
        n=max(e['arr'])+1; o['def']=[e['arr'].get(i,0) for i in range(n)]
    elif 'def' in e: o['def']=e['def']
    for x in ('lo','hi'):
        if x in e: o[x]=e[x]
    out[k]=o
json.dump(out,open('web/defaults.json','w'),separators=(',',':'))
print(len(out))
