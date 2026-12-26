import subprocess,os,re,glob
src='L:/CDPVST/cdp8/NewRelease'
skip={'pview','paview','pdisplay','paudition','pvplay','paplay','recsf','listaudevs'}
def run(args):
    try:
        p=subprocess.run(args,capture_output=True,stdin=subprocess.DEVNULL,timeout=4,cwd='usage')
        return (p.stdout+p.stderr).decode('latin-1')
    except subprocess.TimeoutExpired as e:
        return ((e.stdout or b'')+(e.stderr or b'')).decode('latin-1')[:4000]+'\n[TIMEOUT]'
    except Exception as e: return str(e)
index=[]
for f in sorted(glob.glob(src+'/*.exe')):
    n=os.path.basename(f)[:-4]
    if n in skip: continue
    top=run([f])
    open('usage/%s.txt'%n,'w',encoding='utf-8').write(top)
    # subcommands: words listed in the top usage that answer with a usage of their own
    words=[]
    m=re.search(r'can be any one of(.*?)(Type |$)',top,re.S|re.I)
    if m: words=re.findall(r'[a-z][a-z_0-9]+',m.group(1))
    for w in [] if m else re.findall(r'(?<![\w.])[a-z][a-z_0-9]{1,18}(?![\w.])',top):
        if w not in words: words.append(w)
    subs=[]
    for w in words[:120]:
        t=run([f,w])
        if t!=top and len(t)>60 and (m or re.search(r'USAGE|Usage|usage',t)) and not re.search(r'Unknown|UNKNOWN|Invalid',t):
            open('usage/%s__%s.txt'%(n,w),'w',encoding='utf-8').write(t); subs.append(w)
    index.append((n,subs))
open('usage/_index.txt','w').write('\n'.join('%s: %s'%(n,' '.join(s)) for n,s in index))
