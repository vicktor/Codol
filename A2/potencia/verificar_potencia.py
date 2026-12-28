#!/usr/bin/env python3
"""Inspección de PCB de Còdol A2 con Python 3, sin dependencias.

Uso: python3 verificar_potencia.py /ruta/Codol.kicad_pcb
Lee la placa KiCad 10, no aplica parches. Falla si las redes fijas no concuerdan.
Las métricas suman tramos de cobre, no reconstruyen ni simulan corrientes.
"""
import argparse
import collections
import math
from pathlib import Path
import re
import sys

def leer(s):
    stack = [[]]
    for token in re.findall(r'"(?:[^"\\]|\\.)*"|[()]|[^\s()"]+', s):
        if token == '(':
            stack.append([])
        elif token == ')':
            item = stack.pop()
            stack[-1].append(item)
        else:
            stack[-1].append(token.strip('"'))
    if len(stack)!=1 or len(stack[0])!=1 or stack[0][0][0]!='kicad_pcb':
        raise ValueError("Se requiere una placa completa de KiCad")
    return stack[0][0]

def elems(l,tag):
    return [t for t in l if isinstance(t,list) and t[0]==tag]

def attr(l,tag):
    return (elems(l,tag) or [[None]])[0][1:]

def xy(l,tag="at"):
    return tuple(map(float,attr(l,tag)[:2]))

def inspeccion(ruta):
    pcb=leer(Path(ruta).read_text(encoding="utf-8"))
    nombres={n[1]:n[2] for n in elems(pcb,'net') if len(n)==3}
    def red(item):
        n=(attr(item,"net") or ["-"])[-1]
        return nombres.get(n,n).lstrip("/")
    pads={}
    perforaciones=[]
    rotaciones={}
    pasta=collections.defaultdict(list)
    errores=[]
    valores={}
    locales={}
    fijos={
      "U2":"NTC BAT BAT CHG_OFF GND SEL_500 - GND - SYS SYS ILIM VBUS TMR - ISET GND",
      "U3":"V33 LX2 GND LX1 SYS SYS GND SYS GND V33 GND",
      "U4":"V33 GND V33 - V18",
      "U5":"V33 BCLK WS THSEL MIC_DATA - GND V33 - SD18 TH18 WS18 CK18 V18",
      "U6":"V18 GND WK18 MIC_IRQ V18 V33",
      "U7":"TX_AUDIO SYS GND SD_MODE - - SYS SYS SPKP SPKN GND - - WS GND BCLK GND",
      "U8":"GND GND GND LCD_CS LCD_SCK LCD_SDA LCD_RST GND TP_RST AMP_EN LCD_EN TP_IRQ - SCL SDA V33",
      "U9":"V33 GND LCD_EN - VLCD VLCD",
      "L1":"LX2 LX1",
      "R4":"ISET GND",
      "R5":"ILIM GND",
      "J3":"BAT NTC GND",
      "Q1":"BL_GATE GND LEDK",
      "R10":"SYS LEDA",
      "R6":"V33 SDA", "R7":"V33 SCL",
      **{f'C{i}':red+' GND' for i,red in enumerate("VBUS BAT SYS SYS SYS V33 V33 V33 V18 V33 V18 V18 V33 V18 SYS SYS V33 V33 VLCD VLCD VLCD".split(),4)}
    }
    for f in elems(pcb,'footprint'):
        prop={x[1].lower():x[2] for tag in ('fp_text','property') for x in elems(f,tag)}
        ref=prop.get('reference','')
        if not ref.startswith(('U','R','C','JP','D','J3','J4','L1','Q','TP')):
            continue
        valores[ref]=prop.get('value','')
        if attr(f,'layer')!=['F.Cu']:
            raise ValueError("Esta comprobación considera montaje frontal")
        x,y=xy(f)
        rot=math.radians(float((attr(f,'at')[2:] or [0])[0]))
        rotaciones[ref]=round(math.degrees(rot),6)%360
        for p in elems(f,'pad'):
            if ref in ('JP1','JP2') and 'F.Paste' in attr(p,'layers'):
                errores.append(f"Revisar pasta en puente abierto {ref}")
            if not p[1]:
                if attr(p,'layers')==['F.Paste']:
                    pasta[ref].append((*xy(p),*xy(p,'size')))
                continue
            u,v=xy(p)
            a=x+u*math.cos(rot)+v*math.sin(rot)
            b=y-u*math.sin(rot)+v*math.cos(rot)
            if p[2]=='thru_hole' and ref.startswith('U'):
                perforaciones.append((ref+'.'+p[1],red(p),(a,b),float(attr(p,'drill')[0])))
                continue
            locales[ref+"."+p[1]]=(u,v,*xy(p,"size"))
            pads[ref+'.'+p[1]]=red(p), (a,b), xy(p,'size')

    fijos.update({
      'U11':'TEMP_OK GND NT_HOT NT_COLD VBUS TEMP_OK',
      'Q4':'GATE_OK GND CHG_SINK', 'JP1':'CHG_OFF CHG_SINK', 'JP2':'SEL_500 SYS',
      'R21':'TMR GND', 'R22':'CHG_OFF SYS', 'R23':'SEL_500 GND',
      'R24':'SD18 GND', 'R25':'AMP_EN SD_MODE', 'R12':'SD_MODE GND',
      'Q2':'VLCD TP_SDA SDA', 'Q3':'VLCD TP_SCL SCL',
      'R11':'LCD_EN V33','R26':'VLCD TP_SDA', 'R27':'VLCD TP_SCL',
      'R28':'NTC NT_HOT', 'R29':'NT_HOT NT_COLD', 'R30':'NT_COLD GND',
      'R31':'TEMP_OK VBUS', 'R32':'GATE_OK TEMP_OK', 'R33':'GND GATE_OK',
      'C27':'VBUS GND', 'C28':'GND GATE_OK','TP10':'TEMP_OK', 'J4':'SPKP SPKN',
      'D1':'UDM GND', 'D2':'UDP GND'
    })
    objetivos={'R10':'33R 0.125W','R26':'4k7','R27':'4k7','Q2':'BSS138','Q3':'BSS138',
           'R21':'69k8 1%','R22':'10k','R23':'10k','R24':'100k','R25':'22k','R4':'2k21','R5':'3k24',
           'C18':'100n','C19':'10u','C27':'100n','C28':'220n','JP1':'OPEN','JP2':'OPEN',
           'R28':'150k','R29':'620k','R30':'270k','R31':'100k','R32':'2k2','R33':'1M',
           'U2':'BQ24074RGTR','U3':'TPS63001DRCR','U7':'MAX98357AETE+T','U11':'TLV6700DDCR',
           'L1':'XFL3012-152MEC','Q4':'BSS138','R11':'100k','R12':'100k',
           'C4':'1u','C5':'4u7','C6':'10u','C7':'10u','C8':'100n','C9':'10u','C10':'10u'}
    if 'U10' in valores:
        errores.append('No se admite el traductor de audio de A1 en A2')
    for ref,esperado in objetivos.items():
        if valores.get(ref)!=esperado:
            errores.append(f"Revisar valor {ref}, esperado {esperado}, encontrado {valores.get(ref)}.")
    print(f"Valores nominales contrastados {len(objetivos)}.")
    centros={
        'U2.1':(-1.4,-.75,.6,.24),'U2.17':(0,0,1.68,1.68),'U3.1':(-1.4,-1,.6,.24),'U3.11':(0,0,1.65,2.4),
        'U4.1':(-1.3,-.95,1.1,.6),'U5.1':(-2.9,-1.95,1.5,.45),'U6.1':(-1.1,-.65,.9,.4),
        'U7.17':(0,0,1.23,1.23),'U7.1':(-1.425,-.75,.8,.3),'U8.1':(-2.9,-2.275,1.5,.45),'U9.1':(-1.1,-.65,.9,.4),
        'U11.1':(-1.35,-.95,1.1,.6),'L1.1':(-1.015,0,1,2.9),'L1.2':(1.015,0,1,2.9),
        'D1.1':(-.35,0,.3,.5),'D2.1':(-.35,0,.3,.5)}
    for ref,angulo in [('D1',180),('D2',0),('L1',270)]:
        if rotaciones.get(ref)!=angulo:
            errores.append(f"Revisar orientación de {ref}, esperado {angulo} grados")
    print("Ángulos físicos en PCB, en grados módulo 360",*(f"{r}={rotaciones.get(r)}" for r in ['D1','D2','L1']))
    for ref,obj in [('U2',[(0,0,1.55,1.55)]),('U3',[(0,-.63,1.5,1.06),(0,.63,1.5,1.06)]),('U7',[(0,0,1,1)])]:
        if sorted(pasta[ref])!=obj:
            errores.append(f"Revisar pasta del pad central de {ref}, encontrada {pasta[ref]}")
    taladros=[x for x in perforaciones if x[0]=='U2.17' and x[1]=='GND' and x[3]==.2]
    if len(taladros)!=4:
        errores.append(f"Revisar taladros PTH de U2.17, esperados cuatro de 0,2 mm y encontrados {len(taladros)}")
    for pad,modelo in centros.items():
        if pad not in locales or math.dist(locales[pad],modelo)>.0001:
            errores.append(f"Revisar centro o tamaño {pad}, esperado {modelo}, encontrado {locales.get(pad)}.")
    print(f"Centros y dimensiones locales de muestra contrastados {len(centros)}.")
    for pad,cantidad in [('U3.11',4),('U7.17',1)]:
        if sum(pp==pad and net=='GND' and tal==.2 for pp,net,_,tal in perforaciones)!=cantidad:
            errores.append(f"Revisar vías de {pad}")
    privadas={'CHG_OFF','CHG_SINK','NT_HOT','NT_COLD','NTC','TEMP_OK','GATE_OK',
              'TMR','ISET','ILIM','SEL_500','AMP_EN','SD_MODE','SPKP','SPKN','LX1','LX2'}
    for entrada,(red_real,*_) in pads.items():
        ref,num=entrada.split('.')
        if red_real in privadas and (ref not in fijos or int(num)>len(fijos[ref].split())):
            errores.append(f"Terminal adicional {entrada} en {red_real}")
    total=0
    for ref,lista in fijos.items():
        for i,net in enumerate(lista.split(),1):
            k=ref+'.'+str(i)
            total+=1
            if net=='-' and k in pads and (pads[k][0]=='-' or pads[k][0].startswith('unconnected-')):
                continue
            if k not in pads or pads[k][0]!=net:
                errores.append(f"{k} se esperaba {net}, aparece {pads.get(k, ('ausente',))[0]}")
    print(f"Placa {Path(ruta).name}. Terminales fijos contrastados {total}. Diferencias totales {len(errores)}.")
    for err in errores:
        print(err)
    print("Configuración variable de U2, pines CE, EN1, TMR, ITERM",*[pads.get('U2.'+str(i),('ausente',))[0] for i in (4,6,14,15)])
    vias=elems(pcb,'via')
    for ep in ['U2.17','U3.11','U7.17']:
        if ep not in pads:
            print(ep,"ausente")
            continue
        net,center,(w,h)=pads[ep]
        if net=='-' or net.startswith('unconnected-'):
            print(f"{ep}, EP {w:g} × {h:g} mm sin red, confirmar potencial con fabricante.")
            continue
        cercanas=[xy(v) for v in vias if red(v)==net]
        cercanas.extend(pt for _,n,pt,_ in perforaciones if n==net)
        incluidas=sum(abs(x-center[0])<=w/2 and abs(y-center[1])<=h/2 for x,y in cercanas)
        distancia=min((math.dist(center,p) for p in cercanas),default=math.inf)
        print(f"{ep} {net}, EP {w:g} × {h:g} mm. Centros de vía o PTH del integrado en EP sin rotar {incluidas}. Distancia centro-centro mínima {distancia:.3f} mm.")
    print("Red    vías    anchos en mm y suma de segmentos por ancho en mm")
    for net in ['VBUS','BAT','SYS','V33','V18','VLCD','LX1','LX2','LEDA','LEDK']:
        largos=collections.defaultdict(float)
        for t in elems(pcb,"segment"):
            if red(t)==net:
                largos[float(attr(t,'width')[0])]+=math.dist(xy(t,'start'),xy(t,'end'))
        print(f"{net:6} {sum(red(v)==net for v in vias):4}   "+'  '.join(f"{w:g} → {l:.3f}" for w,l in sorted(largos.items())))
    print("Se omiten áreas vertidas, arcos y longitudes de vías. Esta tabla no prueba DRC ni capacidad térmica.")
    return int(bool(errores))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("placa")
    sys.exit(inspeccion(p.parse_args().placa))
