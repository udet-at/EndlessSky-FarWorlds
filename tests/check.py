"""Static checks: text hygiene, unknown references, and name collisions with the base game.
Usage: check.py <endless-sky folder> [...]"""
import collections, glob, os, re, sys
D=os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","data","far worlds","")
files={f.split("/")[-1]:open(f).read() for f in sorted(glob.glob(D+"*.txt"))}
bad=0
def P(*a):
    global bad; bad+=1; print(*a)
for n,s in files.items():
    for i,l in enumerate(s.split("\n"),1):
        if any(ord(c)>126 for c in l): P(n,i,"non-ascii",[c for c in l if ord(c)>126][:3])
        if l.rstrip()!=l: P(n,i,"trailing space")
        if l.startswith(" "): P(n,i,"space indent")
        t=l.strip()
        if t.startswith("`") and t.count("`")%2: P(n,i,"unbalanced backtick",t[:60])
        if t.count("*")%2 and t.startswith("`"): P(n,i,"odd asterisks",t[:90])
        if t.startswith("`") and t.replace('""','').count('"')%2 and not re.search(r'"[^"]*$',t): P(n,i,"quote",t[:80])
        if re.search(r"\b(\w+) \1\b",t) and t.startswith("`"):
            m=re.search(r"\b(\w+) \1\b",t)
            if m[1].lower() not in("had","that","please","half","whiskey","very"): P(n,i,"doubled word",m[0],"|",t[max(0,m.start()-30):m.end()+30])
all_="\n".join(files.values())
missions=set(re.findall(r'^mission "([^"]+)"',all_,re.M)); events=set(re.findall(r'^event "([^"]+)"',all_,re.M)); convs=set(re.findall(r'^conversation "([^"]+)"',all_,re.M))
for n,s in files.items():
    for m in re.finditer(r'"(Far (?:Worlds|Jobs): [^"]+?): (active|done|failed|offered|declined|aborted)"',s):
        if m[1] not in missions: P(n,"unknown mission",m[1])
    for m in re.finditer(r'^\t+event "([^"]+)"',s,re.M):
        if m[1] not in events: P(n,"unknown event",m[1])
    for m in re.finditer(r'^\t+conversation "([^"]+)"',s,re.M):
        if m[1] not in convs: P(n,"unknown conversation",m[1])
used=set(re.findall(r'^\t+(?:event|conversation) "([^"]+)"',all_,re.M))
for e in events|convs:
    if e not in used: P("never used:",e)
# collisions with vanilla
kinds="mission event ship outfit system planet government fleet conversation phrase news shipyard outfitter start galaxy color effect wormhole substitutions".split()
mine={k:set(re.findall(r'^%s "?([^"\n]+?)"?$'%k,all_,re.M)) for k in kinds}
for ver in sys.argv[1:]:
    txt="\n".join(open(f,errors="replace").read() for f in glob.glob(ver+"/data/**/*.txt",recursive=True))
    for k in kinds:
        v=set(re.findall(r'^%s "?([^"\n]+?)"?$'%k,txt,re.M)); c=mine[k]&v
        if c: P(ver,"collision",k,c)
# duplicate definitions / labels
for k in kinds:
    c=collections.Counter(re.findall(r'^%s "?([^"\n]+?)"?$'%k,all_,re.M))
    for x,y in c.items():
        if y>1: P("defined twice",k,x)
END = ("goto", "accept", "decline", "defer", "launch", "flee", "depart", "die")
def depth(l): return len(l) - len(l.lstrip("\t"))
def hidden_gotos(name, text):
    """The game skips the goto of a paragraph that is hidden by "to display". If one of several alternative paragraphs
    ends in a goto, then every one of them has to, or the conversation runs on into the wrong branch."""
    L = text.split("\n"); i = 0; group = []
    while i < len(L):
        found = False
        if re.match(r"\t+`", L[i]):
            d = depth(L[i]); j = i + 1
            while j < len(L) and L[j].strip() and depth(L[j]) > d: j += 1
            kids = [k.strip() for k in L[i+1:j] if depth(k) == d + 1]
            parent = next((L[k].strip() for k in range(i - 1, -1, -1) if L[k].strip() and depth(L[k]) < d), "")
            if parent != "choice" and "to display" in kids:
                found = True; group.append((i + 1, next((k for k in kids if k.split()[0] in END), None)))
            i = j
        else: i += 1
        if group and not found:
            for line, end in group:
                if end != group[-1][1]: P(name, line, "alternative paragraph lacks", group[-1][1])
            group = []
for n,s in files.items(): hidden_gotos(n,s)
print("words of prose:",sum(len(re.sub(r'[`"<>*]',' ',l).split()) for l in all_.split("\n") if "`" in l)); print({k:len(v) for k,v in mine.items() if v}); print("issues:",bad)
sys.exit(bool(bad))
