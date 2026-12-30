"""Pone otro medios.wasm en la pagina: python3 reemplazar.py index.html medios.wasm"""
import sys,base64,re
p,w=sys.argv[1:3];t=open(p,encoding='utf-8',newline='').read();n=base64.b64encode(open(w,'rb').read()).decode()
t,k=re.subn(r'(<script type="text/plain" id="medios">)[^<]*',lambda m:m[1]+n,t)
if k!=1:sys.exit('no encontre el modulo en '+p)
open(p,'w',encoding='utf-8',newline='').write(t);print('listo:',p)
