#!/usr/bin/env python3
"""Còdol A2. Modelo estático de un pack 10 kΩ B3435 y una ventana TLV6700.
Unidades internas SI. Entrada de comparador positiva para corriente absorbida.
No reproduce dinámica de carga ni autoriza a conectar un pack.
"""
import csv
from itertools import product
from math import exp, log
from pathlib import Path
import argparse

ETAPAS = {
    # Nombre, entrada, umbral mínimo/típico/máximo en V
    "corte_caliente": ("A", (.387, .3945, .400)),
    "rearme_caliente": ("A", (.396, .400, .404)),
    "corte_frio": ("B", (.396, .400, .404)),
    "rearme_frio": ("B", (.387, .3945, .400)),
}

def temp(r, r25=10_000, beta=3435):
    return 1/(1/298.15+log(r/r25)/beta)-273.15

def resistencia(t,r25=10_000,beta=3435):
    return r25*exp(beta*(1/(273.15+t)-1/298.15))

def trip(entrada,ref,its,r1,r2,r3,ia,ib,r25,beta):
    # TS ---- R1 ---- A ---- R2 ---- B ---- R3 ---- GND
    #  +----- NTC --------------------------------- GND
    if entrada == "A":
        va = ref
        i2 = (va + r3*ib)/(r2+r3)
        vb = va - i2*r2
    else:
        vb = ref
        i2 = vb/r3 + ib
        va = vb + i2*r2
    i1 = i2 + ia
    vts = va + i1*r1
    r = vts / (its - i1)
    assert abs((vts-va)/r1 - (va-vb)/r2 - ia) < 1e-12
    assert abs((va-vb)/r2-vb/r3-ib) < 1e-12
    assert abs(vts/r+(vts-va)/r1-its) < 1e-12
    return temp(r,r25,beta),r,vts

def resultados(tol_r=.01,tol_ntc=.01,tol_beta=.01):
    def extremos(x,tol):
        return x*(1-tol),x*(1+tol)
    for nombre,(entrada,(lo,nom,hi)) in ETAPAS.items():
        tip = trip(entrada,nom,75e-6,150e3,620e3,270e3,0,0,10e3,3435)
        casos = product((lo,hi),(72e-6,78e-6),extremos(150e3,tol_r),
                        extremos(620e3,tol_r),extremos(270e3,tol_r),
                        (-25e-9,25e-9),(-15e-9,15e-9),
                        extremos(10e3,tol_ntc),extremos(3435,tol_beta))
        filas = [trip(entrada,*c) for c in casos]
        yield [nombre,len(filas),*[round(y,4) for i,col in enumerate(zip(*filas)) for y in (min(col),tip[i],max(col))]]

def calcular(fichero=None):
    rows = list(resultados())
    titulo = ["Evento","Casos"]+[u+'_'+tipo for u in ['T_C','R_NTC_ohm','V_TS_V'] for tipo in ['min','tip','max']]
    if fichero:
        with Path(fichero).open("w",encoding='utf-8',newline='') as h:
            writer=csv.writer(h)
            writer.writerow(titulo)
            writer.writerows(rows)
    print("B3435 con R25 y beta al ±1 %, resistencias al ±1 %. Modelo estático.")
    print("Evento              Casos   mín.   típ.   máx. °C")
    for nombre,n,a,b,c,*_ in rows:
        print(f"{nombre:19} {n:5} {a:6.2f} {b:6.2f} {c:6.2f}")
    print("Tensión TS con 10 kΩ de prueba a 25 °C y escalera nominal en paralelo, sin fuga")
    print(*(f"{i*1e-6/(1/1e4+1/1040000):.4f} V" for i in [72,75,78]))
    print("Conexión directa sin supervisor. Temperaturas típicas frío y calor",
          *(f"{temp(r):.2f} °C" for r in [28000,4000]))
    print("Sensibilidad si los tres resistores se desvían ±1,5 % y R25 ±3 % con beta ±1 %")
    for nombre,n,a,b,c,*_ in resultados(.015,.03,.01):
        print(f"{nombre:19} {n:5} {a:6.2f} {b:6.2f} {c:6.2f}")
    for t in (0,5,25,40,45):
        assert abs(temp(resistencia(t))-t)<1e-8
    if not (rows[0][4] < 45 and rows[2][2] > 0):
        raise SystemExit("Fallo de margen estático en la configuración nominal de tolerancias")

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", help="Escribir tabla de extremos calculados en esta ruta")
    calcular(parser.parse_args().csv)
