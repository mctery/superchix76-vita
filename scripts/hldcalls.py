# hldcalls.py <file.c>: which game functions call which did3d table entries, (*(int *)(x + 0x14) + off).
import re,sys
names="magic GetDriverName EnumerateDevices StartDriver StartDevice StopDevice StopDriver SetBackdrop BeginScene EndScene GetTextureFormats LoadTexture QueryTexture ConvertTexture UnloadTexture LockTexture UnlockTexture ReloadTexture DrawPrimitiveBegin DrawPrimitiveContinue DrawPrimitiveEnd GetState SetState GetDriverCaps GetRenderState SetRenderState SendCommand ImageLoad ImageUnload PictureAdd PictureRemove PictureSetRect PictureMoveTo".split()
s=open(sys.argv[1]).read(); out={}
for p in re.split(r'(?m)^// ==== ',s)[1:]:
    a=p.split(' ',1)[0]
    for m in re.finditer(r'0x14\) \+ (0x[0-9a-f]+|\d+)\)\)',p):
        o=int(m.group(1),0)
        if o%4==0 and 4<=o<=0x80: out.setdefault(names[o//4],{}).setdefault(a,0); out[names[o//4]][a]+=1
for n in names[1:]: print(n,' '.join('%s%s'%(a,'x%d'%c if c>1 else '') for a,c in out.get(n,{}).items()))
