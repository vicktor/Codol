#!/usr/bin/env python3
"""Inspección de PCB de Còdol con Python 3, sin dependencias.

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

