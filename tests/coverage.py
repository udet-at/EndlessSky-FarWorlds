"""Lists the lines of the story that no storybot transcript contains. Usage: coverage.py out [out2 ...]"""
import collections, glob, os, re, sys
D=os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","data","far worlds","")
out=sys.argv[1:] or ["out"]
T=""; late=collections.Counter(); runs=0; ends=collections.Counter(); offered=collections.Counter(); news=set()
for d in out:
    for f in glob.glob(d+"/*-*.txt"):
        s=open(f,errors="replace").read(); T+=s; runs+=1
        m=re.search(r"### late\n(.*?)###",s,re.S)
        if m:
            for l in m[1].split("\n"):
                if l: late[re.sub(r" x\d+$","",l)]+=1
        m=re.search(r"### news\n(.*?)###",s,re.S)
        if m: news|=set(m[1].split("\n"))
        m=re.search(r"### offered\n(.*?)###",s,re.S)
        for l in (m[1] if m else "").split("\n"):
            if l: offered[re.sub(r" x\d+$","",l)]+=1
        m=re.search(r'"far: ending ([^"]+)"',s); ends[m[1] if m else "-"]+=1
N=lambda s:re.sub(r"[^a-z0-9]","",s.lower())
seen=N(T)
tot=miss=0; Q="-q" in sys.argv
allm=set()
for f in sorted(glob.glob(D+"far [0-9]*.txt"))+[D+"far side stories.txt",D+"far start.txt",D+"far jobs.txt"]:
    mis="?"; lines=open(f).read().split("\n"); bad=[]
    for i,l in enumerate(lines,1):
        m=re.match(r'(mission|conversation) "([^"]+)"',l)
        if m: mis=m[2]; m[1]=="mission" and allm.add(mis)
        t=l.strip(); 
        m=re.search(r'`(.*)`$',t)
        if not m or t.startswith(("log","description","name")): continue
        parts=[N(x) for x in re.split(r"<[^>]*>",m[1])]; k=max(parts,key=len)[:60]
        if len(k)<4: continue
        choice=t.startswith("`\t(") or (t.startswith("`\t\"") and False)
        tot+=1
        if k not in seen: miss+=1; bad.append((i,mis,m[1].strip()[:110]))
    if bad:
        print("##",f.split("/")[-1],len(bad))
        for b in bad: print("  %d [%s] %s"%b)
print("runs",runs,dict(ends)); print("lines",tot,"unseen",miss,"%.1f%% covered"%(100-100*miss/tot))
print("never offered:",[m for m in allm if m not in offered])
n=set(re.findall(r'(?m)^news "([^"]+)"',open(D+"far news.txt").read())); print("news never seen:",n-news)
print("late:"); [print("  ",k,v) for k,v in late.most_common()]
