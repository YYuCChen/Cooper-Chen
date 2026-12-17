"""Local build only. Rasterize the four faces used by the approved drawings.
Store row runs of 4-bit coverage, without a font file or full-screen texture."""
from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
from itertools import groupby
glyphs=[];rows=[];data=[]
for face,(name,h,chars) in enumerate([
    ('Arial Bold Italic',88,'0123456789.-+%:'),
    ('Arial Bold Italic',36,'0123456789.-+%: Lkmgins/hbarRPM°CVEST'),
    ('Arial Bold',26,'0123456789.-+%: /ABCDEFGHIJKLMNOPQRSTUVWXYZ°λkm'),
    ('Impact',126,'0123456789.-+%'),
    ('Impact',48,'km/h'),
    ('Arial Bold',53,'0123456789°-'),('DIN Alternate Bold',36,'0123456789-°'),
    ('Arial Bold Italic',94,'DNRPSM1234567-')]):
    f=ImageFont.truetype('/System/Library/Fonts/Supplemental/'+name+'.ttf',h*3)
    for c in chars:
        x,y,r,b=f.getbbox(c,anchor='ls')
        w=max(1,(r-x+2)//3);t=max(1,(b-y+2)//3)
        a=Image.new('L',(w*3,t*3))
        ImageDraw.Draw(a).text((-x,-y),c,255,font=f,anchor='ls')
        a=a.resize((w,t),Image.Resampling.LANCZOS).load()
        assert w<193
        glyphs.append((ord(c),len(rows),face,h,round(x/3),round(y/3),w,t,round(f.getlength(c)/3*8)))
        for j in range(t):
            rows.append(len(data))
            for value,g in groupby((a[i,j]+8)//17 for i in range(w)):
                n=len(list(g))
                while n:
                    k=min(n,255)
                    data.append((min(15,k)<<4)+value)
                    if k>=15:data.append(k)
                    n-=k
assert len(data)<65536 and len(rows)<65536
def array(f,name,seq):
    f.write('static const '+name+'[]={\n')
    for i in range(0,len(seq),24): f.write(','.join(map(str,seq[i:i+24]))+',\n')
    f.write('};\n')
with Path('src/cc_atlas.inc').open('w') as f:
    array(f,'Glyph glyphs',['{'+','.join(map(str,g))+'}' for g in glyphs])
    array(f,'unsigned short offsets',rows)
    array(f,'unsigned char runs',data)
print('glyphs/rows/runs',len(glyphs),len(rows),len(data))
