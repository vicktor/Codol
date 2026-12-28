"""Revisión dimensional de Còdol A2. Coordenadas en mm con origen en centro de F.Cu."""
from math import hypot, pi, sqrt, atan
from pathlib import Path
import csv

J1_Y = 12.25
BOCA = J1_Y + 4.2
J2_N, J2_S = 22.65, 30
PARED, MONTAJE = 1.2, 0.4
PACK_X, PACK_W, PACK_H = 4,41,63
MIC = (-20.708,-16.72)
DIR = Path(__file__).parent


def margen(x,y,R=8,pared=PARED):
    """Distancia positiva hasta el límite útil de la caja redondeada."""
    dx,dy=abs(x)-32+R,abs(y)-35+R
    return R-min(max(dx,dy),0)-hypot(max(0,dx),max(0,dy))-pared-MONTAJE


def curva_s(vuelo, subida, radio):
    """Dos arcos iguales tangentes a horizontales o dos cuartos y tramo vertical."""
    if subida == 0:
        return vuelo, None, vuelo
    minimo = 2*sqrt(radio*subida-subida**2/4) if subida<2*radio else 2*radio
    if subida > vuelo:
        r = vuelo/2
        return pi*r + subida - vuelo,r,vuelo-minimo
    r = (vuelo**2+subida**2)/(4*subida)
    return 4*r*atan(subida/vuelo),r,vuelo-minimo


def flex(dy,z,r,entrada,resalte):
    """Trayectoria sin quiebros. Los márgenes negativos invalidan la hipótesis."""
    salida = 31.62 + dy
    libre = max(3.31+.20+resalte,z-2*r)
    l1,r1,m1 = curva_s(salida-J2_S,libre-(z-2*r),r)
    l2,r2,m2 = curva_s(J2_N-BOCA,libre-entrada,r)
    longitud = pi*r + l1 + J2_S-J2_N + l2 + 5.0
    return [longitud,27.01-longitud,26.51-longitud,m1,m2,
            margen(0,salida+r),z-libre,r1,r2,z-2*r]


def carcasa():
    oeste=PACK_X-PACK_W/2
    este=PACK_X+PACK_W/2
    alto=sum((.30,4.15,.20,5.10,1.76,1.20,8.10,1.0,1.20,.40))
    # Ebyte 100 mm. Salida supuesta hacia el este, bucle al costado derecho.
    y=(100-(26.5+6.5*pi+5.25*pi+26.65+13.29))/2
    total=26.5+6.5*pi+(26.65+y)+5.25*pi+(13.29+y)
    return {
        'margen_caja_pack':margen(este,PACK_H/2),
        'margen_caja_pcb_X':margen(30,0),
        'margen_caja_cara_sup_R4':margen(29.63,32.12,4),
        'margen_caja_altavoz_con_cuna':margen(-29.5,15),
        'margen_pack_al_centro_del_micro':oeste-MIC[0],
        'margen_pack_al_conducto_diametro4':oeste-MIC[0]-2,
        'margen_pack_a_cuna_altavoz':oeste-(-17.5),
        'margen_conducto_a_cuna':-5-(MIC[1]+2),
        'altura_total':alto,
        'reserva_vertical':24-alto,
        'coax_radio_eje_minimo':5.25,
        'coax_Y_maximo':y+5.25,
        'coax_largo_plano':total,
    }


def escribir():
    valores=carcasa()
    with (DIR/'margenes.csv').open('w',newline='',encoding='utf-8') as f:
        out=csv.writer(f)
        out.writerow(['magnitud','mm'])
        for nombre,v in valores.items():
            out.writerow([nombre,round(v,4)])
    with (DIR/'flex.csv').open('w',newline='',encoding='utf-8') as f:
        out=csv.writer(f)
        out.writerow(['dy_panel_mm','z_salida_mm','radio_mm','z_boca_mm','resalte_abajo_mm','recorrido_mm',
                      'margen_nom_mm','margen_corto_mm','margen_S1_mm','margen_S2_mm','margen_pared_mm',
                      'hueco_superior_mm','radio_S1_mm','radio_S2_mm','z_bajo_giro_mm'])
        for dy in (0,.5):
            for z in (5,5.1):
                for r in (1,1.25,1.5):
                    for boca in (1,1.25,1.5,2):
                        for saliente in (0,1.35):
                            fila=flex(dy,z,r,boca,saliente)
                            out.writerow([dy,z,r,boca,saliente]+[round(v,4) if v is not None else '' for v in fila])
    if not all(v>0 for v in valores.values()):
        raise ValueError('Revisar las holguras y dimensiones de la caja.')
    assert abs(valores['altura_total']-23.41)<1e-8
    assert abs(valores['coax_largo_plano']-100)<1e-8
    caso=flex(.5,5.1,1,1.5,1.35)
    assert min(caso)>0 and abs(caso[0]-25.8308)<1e-4
    assert flex(0,5.1,1,1.5,1.35)[3]<0
    assert flex(.5,5.1,1.25,1.5,1.35)[3]<0
    print('Gálibos nominales calculados. Comprobar flex y clavija de J2 en maqueta.')


if __name__ == '__main__':
    escribir()
