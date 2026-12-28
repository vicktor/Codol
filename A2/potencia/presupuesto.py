#!/usr/bin/env python3
"""Còdol A2. Modelos de dimensionado en unidades SI para banco sin batería.
No modela transitorios, tolerancias de propagación, PCM ni estabilidad de lazo.
"""
import argparse
import csv
from itertools import product
from math import log
from pathlib import Path


def paralelo(x, y):
    return x*y/(x+y)


def sd(voh, serie, abajo, interna):
    return voh/(1+serie/paralelo(abajo, interna))


def carga():
    print("U2 con R_ISET = 2210 ohm y R_TMR = 69.8 kohm al 1 %")
    print("Irápida, Ipre, Iterm500, Iterm100 [mA], tpre [min], trápida [h], 2.5Ah/Irápida [h]")
    for k_i,k_p,f500,f100,k_t,m in ((797,70,.09,.027,36,-.01),
                                      (890,88,.10,.033,48,0),
                                      (975,106,.11,.04,60,.01)):
        r=2210*(1-m)
        i=k_i/r
        segundos=69.8*(1+m)*k_t
        print(*(f"{v:.3f}" for v in (i*1000,k_p/r*1000,i*f500*1000,
              i*f100*1000,segundos/60,segundos/360,2.5/i)))
    print("U2 disipación [W], incremento teórico con 44.5 K/W [K]")
    for vin,sys,i_sys,vbat,i_bat in ((5,4.4,.05,3.4,.403),(5.25,4.4,.04,3.11,.445)):
        p=(vin-sys)*i_sys+(vin-vbat)*i_bat
        print(f"{p:.4f} {p*44.5:.2f}")


def puerta():
    vg=5*1e6/(1e6+102200)
    tau1=paralelo(1e6,102200)*220e-9
    t1=-tau1*log(1-.7/vg)
    tau2=paralelo(1e6,2200)*220e-9
    t2=tau2*log((vg-.25)/(.7-.25))
    t3=1e6*220e-9*log(vg/.7)
    print("Q4 Vg [V], tau1, hasta 0.7 al subir, tau2, hasta 0.7 al bajar, descarga solo 1 Mohm [ms]")
    print(f"{vg:.3f}",*(f"{x*1e3:.3f}" for x in (tau1,t1,tau2,t2,t3)))
    assert t1>.00045 and vg>2.5
    vs=[sd(*t) for t in product((2.4,3.5),(22e3*.99,22e3*1.01),
                                (99e3,101e3),(92e3,108e3))]
    print("SD_MODE en alto mín/típ/máx [V]")
    print(*(f"{x:.4f}" for x in (min(vs),sd(3.3,22e3,100e3,100e3),max(vs))))
    assert min(vs)>1.5 and max(vs)<2.5+.3


def consumo(sys,i33,pa,ef,ea,aux):
    """I33 es toda la carga del regulador. Pa es la potencia útil de un seno.
    Aux excluye el amplificador y la entrada del convertidor.
    """
    assert pa <= sys**2/(2*8), "Una senoidal así excedería la amplitud ideal sobre 8 ohm"
    i_in=i33*3.3/(ef*sys)
    i_audio=pa/(ea*sys)
    total=i_in+i_audio+aux
    return (sys,i33,pa,ef,ea,aux,i_in,i_audio,total,1.25-total)


def calcular(destino):
    carga()
    puerta()
    print("L1 calculado en elevación. SYS [V], I_in, rizado pp, pico, pico x 1.2 [A]")
    for v in (2.5,2.8,3.0,3.2):
        i_in=.6*3.3/(.85*v)
        ripple=v*(1-v/3.3)/(1.2e-6*1.25e6)
        pico=i_in+.5*ripple
        print(*(f"{x:.4f}" for x in (v,i_in,ripple,pico,pico*1.2)))
        if v==2.8:
            assert pico*1.2<1.3
    campos=["SYS_V","I_V33_A","P_audio_W","eta_U3","eta_U7","I_otras_SYS_A",
            "I_U3_A","I_U7_A","I_total_SYS_A","margen_hasta_1p25_A"]
    filas=[consumo(v,.6,p,ef,ea,.08) for ef,ea in ((.85,.80),(.8,.7))
           for v,p in ((2.5,.35),(2.8,.40),(3.2,.50),(3.7,.75),(4.1,1.0))]
    filas.append(consumo(2.8,.80,.40,.85,.80,.08))
    assert any(r[-1]<0 for r in filas) and any(r[-1]>0 for r in filas)
    print(*campos)
    for fila in filas:
        print(*(f"{x:.4f}" for x in fila))
    if destino:
        with Path(destino).open("w",encoding='utf-8',newline='') as f:
            w=csv.writer(f)
            w.writerow(campos)
            w.writerows([[round(x,5) for x in fila] for fila in filas])


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", help="Guardar los escenarios de carga simultánea en esta ruta")
    calcular(parser.parse_args().csv)
