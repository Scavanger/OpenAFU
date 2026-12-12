import re,os,json,sys
root=sys.argv[1] if len(sys.argv)>1 else os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','src')
pat=re.compile(r'(?:static\s+)?(?:inline\s+)?(?:constexpr|const)\s+(?:static\s+)?([A-Za-z_:][\w:<>, ]*?)\s+(\w+)\s*((?:\[[^\]]*\])+)\s*=\s*\{', re.S)
out=[]
for dp,dn,fn in os.walk(root):
  for f in fn:
    if not f.endswith(('.cpp','.h','.inc')): continue
    p=os.path.join(dp,f); s=open(p,errors='ignore').read()
    for m in pat.finditer(s):
      # find matching brace
      i=m.end()-1; d=0
      for j in range(i,len(s)):
        if s[j]=='{': d+=1
        elif s[j]=='}':
          d-=1
          if d==0: break
      body=s[i:j+1]
      line=s.count('\n',0,m.start())+1
      # context comments: same line and 3 lines before
      lines=s.split('\n'); ctx='\n'.join(lines[max(0,line-4):line+1])
      addrs=re.findall(r'0x(1[0-9a-f]{5}|2[01][0-9a-f]{4})\b',ctx+body[:0])
      nobody=re.sub(r'//[^\n]*','',body); nobody=re.sub(r'/\*.*?\*/','',nobody,flags=re.S)
      toks=re.findall(r"-?0x[0-9a-fA-F]+|-?\d+\.\d+f?|-?\d+|'.'|\"[^\"]*\"|[A-Za-z_][\w:]*",nobody)
      out.append(dict(file=p[len(root)+1:],line=line,type=m.group(1).strip(),name=m.group(2),dims=m.group(3),addrs=addrs,toks=toks))
json.dump(out,open('/tmp/tables.json','w'))
print(len(out))
for t in out: print(t['file'],t['line'],t['type'],t['name'],t['dims'],len(t['toks']),t['addrs'][:3])
