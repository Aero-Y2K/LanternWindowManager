# Packs the sample papers into docs.h
D={}
exec(open('papers.txt').read())
out=[]
for n,t in D.items():
    t=' '.join(t.split())
    out.append('"%s\\0%s\\0"'%(n,t.replace('"','\\"')))
open('docs.h','w').write('/* made by docs.py from papers.txt */\nstatic const char papers[] =\n'+'\n'.join(out)+'\n"\\0";\n')
print(len(D), sum(len(' '.join(v.split())) for v in D.values()))
