"""Revisión independiente de cobre guardado, polaridades, tabla de redes y centrado de montaje."""
from pathlib import Path
import math,csv,sys
from cad import leer,elems,attr,xy
base=Path(__file__).resolve().parent
A0='--a0' in sys.argv
folder=Path(sys.argv[-1]) if A0 else base/'KiCad'
pcb=leer((folder/'Codol.kicad_pcb').read_text())
def red(s):return (attr(s,'net') or ['-'])[-1].lstrip('/')
def csvf(name):
 with (folder/(name+'.csv')).open(encoding='utf-8-sig',newline='') as f:return list(csv.DictReader(f))
def ok(cond,msg):
 if not cond: raise ValueError(msg)
def prop(f,k):
 return next(a[2] for a in elems(f,'property') if a[1]==k)
fp={prop(f,'Reference'):f for f in elems(pcb,'footprint')}
def punto(f,p):
 x,y=xy(f);u,v=xy(p)
 ang=math.radians(float((attr(f,'at')[2:] or [0])[0]))
 return x+u*math.cos(ang)+v*math.sin(ang), y-u*math.sin(ang)+v*math.cos(ang)
pads={};nets={}
for r,f in fp.items():
 for p in elems(f,'pad'):
  if not p[1]:continue
  t=r+'.'+p[1]; n=red(p)
  if not n.startswith('unconnected-') and n!='-':nets.setdefault(n,set()).add(t)
  if p[2]=='smd': pads[t]=(n,punto(f,p))
for n in ('DP','DM','UDP','UDM'):
 ts=[s for s in elems(pcb,'segment') if red(s)==n];nv=sum(red(s)==n for s in elems(pcb,'via'))
 print(f"{n}   suma de pistas {sum(math.dist(xy(s,'start'),xy(s,'end')) for s in ts):.5f} mm, vías {nv}, anchos {sorted(set(float(attr(s,'width')[0]) for s in ts))} mm")
 if not A0:
  ok(nv==0 and all(attr(s,'layer')==['F.Cu'] and float(attr(s,'width')[0])==.16 for s in ts),n)
if A0:sys.exit(0)
expected={l['Red']:set(l['Terminales'].split()) for l in csvf('Conexiones')}
ok(nets==expected,'Diferencia entre PCB y tabla de redes')
print('Redes verificadas contra Conexiones.csv',len(nets),'terminales vinculados',sum(map(len,nets.values())))
bom={row['Designator']:row for row in csvf('BOM_REVISION')}
cpl={row['Designator']:row for row in csvf('CPL_REVISION')}
pos={row['Ref']:row for row in csvf('Posicion_KiCad')}
ok(set(fp)==set(pos) and len(fp)==94,'Inventario')
ok(len(csvf('BOM_REVISION'))==len(csvf('CPL_REVISION'))==len(bom)==len(cpl)==79,'Posiciones')
ok(set(bom)==set(cpl)==set(fp)-{'J3','J4','SW1','JP1','JP2',*['TP'+str(i) for i in range(1,11)]},'Selección')
for r,row in cpl.items():
 f=fp[r];x,y=xy(f);p=pos[r]
 ok(bom[r]['Comment']==p['Val']==prop(f,'Value') and bom[r]['Footprint']==p['Package']==f[1].split(':')[-1] and bom[r]['LCSC Part #'],r+' BOM')
 ok(row['Layer'].lower()==p['Side']=='top' and attr(f,'layer')==['F.Cu'],r+' cara')
 for axis,coord in [('X',x-70),('Y',130-y)]:
  ok(max(abs(u-coord) for u in [float(p['Pos'+axis]),float(row['Mid '+axis][:-2])])<.0001,r+' centro')
 ok(float(row['Rotation'])%360==float(p['Rot'])%360==float((attr(f,'at')[2:] or [0])[0])%360,r+' rotación')
 ok(len(elems(f,'fp_rect'))>=2 or r in ['D1','D2'],r+' perfil')
print('Coinciden CAD, fichero de posición KiCad, BOM y CPL para las 79 piezas de montaje. 15 posiciones auxiliares.')
for n,items in {'DM':'U1.13 R16.2','DP':'U1.14 R15.2','UDM':'R16.1 D1.1 J2.5 J2.7','UDP':'R15.1 D2.1 J2.6 J2.8','CC1':'J2.4 R2.1','CC2':'J2.10 R3.1'}.items():ok(nets[n]==set(items.split()),n+' pinout')
for r,val in [('R15','22R'),('R16','22R'),('R2','5k1'),('R3','5k1')]:ok(prop(fp[r],'Value')==val,r+' valor')
for i,n in enumerate('WS18 GND GND WK18 TH18 CK18 V18 SD18'.split(),1):ok(pads[f'MK1.{i}'][0]==n,'MK1')
npth=[(punto(f,p),float(attr(p,'drill')[0])) for f in fp.values() for p in elems(f,'pad') if p[2]=='np_thru_hole']
for x,y,d in [(79.292,83.28,.5),(97.11,123.72,.65),(102.89,123.72,.65)]:ok(any(math.dist((x,y),pt)<1e-5 and diam==d for pt,diam in npth),'NPTH')
print('Puerto acústico y ambos centradores de USB conformes a sus coordenadas previstas. Polaridades USB, pines MK1 y resistencias contrastados.')
def trazo(n):
 return sum(math.dist(xy(s,'start'),xy(s,'end')) for s in elems(pcb,'segment') if red(s)==n)
ok(abs(trazo('UDP')+trazo('DP')-trazo('UDM')-trazo('DM'))<.01,'asimetría')
# Barrido de las tres líneas longitudinales del par contra el plano realmente guardado.
gnd=next(z for z in elems(pcb,'zone') if red(z)=='GND' and attr(z,'layer')==['In1.Cu'])
polys=[[tuple(map(float,p[1:])) for p in elems(attr(poly,'pts'),'xy')] for poly in elems(gnd,'filled_polygon')]
from collections import defaultdict
buckets=defaultdict(list)
for poly in polys:
 for (x,y),(X,Y) in zip(poly,poly[1:]+poly[:1]):
  if y==Y:continue
  for i in range(math.floor(min(y,Y)*10),math.floor(max(y,Y)*10)+1):buckets[i].append((x,y,X,Y))
def inside(x,y):
 return sum((b>y)!=(d>y) and x<(c-a)*(y-b)/(d-b)+a for a,b,c,d in buckets[math.floor(y*10)])%2
for name in ['DP','DM','UDP','UDM']:
 total=0;bad=0;first=None
 for s in elems(pcb,'segment'):
  if red(s)!=name:continue
  (x,y),(X,Y)=xy(s,'start'),xy(s,'end')
  L=math.hypot(X-x,Y-y);steps=math.ceil(L/.025)
  for i in range(steps+1):
   for j in [-.080,0,.080]:
    pt=(x+(X-x)*i/steps-j*(Y-y)/L,y+(Y-y)*i/steps+j*(X-x)/L)
    total+=1
    if not inside(*pt):bad+=1;first=first or pt
 print(name,'muestras sin GND bajo cobre',bad,'de',total,'primera',first)
 ok(bad==0,'Discontinuidad bajo USB')
