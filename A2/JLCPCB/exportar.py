"""Exportar el disco Còdol con KiCad 10 en formato RS-274X clásico."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

HERE=Path(__file__).resolve().parent
PCB=HERE.parent/'KiCad'/'Codol.kicad_pcb'
CLI=os.environ.get('KICAD_CLI') or shutil.which('kicad-cli') or '/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli'
LAYERS='F.Cu,In1.Cu,In2.Cu,In3.Cu,In4.Cu,B.Cu,F.Mask,B.Mask,F.Paste,F.Silkscreen,B.Silkscreen,Edge.Cuts'
def run(*args):
    subprocess.run([CLI,'pcb',*args,str(PCB)],check=True)

def export(out):
    with tempfile.TemporaryDirectory() as root:
        loc=root+'/'
        run('drc','--refill-zones','--schematic-parity','--exit-code-violations','-o',loc+'drc.txt')
        run('export','gerbers','--no-x2','--no-netlist','--disable-aperture-macros',
            '--use-drill-file-origin','--precision','5','--layers',LAYERS,'-o',loc)
        run('export','drill','--format','excellon','--excellon-separate-th','--drill-origin','plot',
            '--excellon-units','mm','-o',loc)
        layers={}
        for p in sorted(Path(root).glob('Codol-*')):
            if p.suffix=='.gbrjob': continue
            data=p.read_text()
            if p.suffix!='.drl':
                data='\n'.join(l for l in data.splitlines() if not l.startswith('G04 #@!'))+'\n'
                if '%FSLAX45Y45*%' not in data or '%AM' in data or not data.endswith('M02*\n'):
                    raise ValueError(p.name)
            layers[p.name.replace('.gm1','.gko')]=data
        if len(layers)!=14 or sum(n.endswith('.drl') for n in layers)!=2:
            raise ValueError('Revisar el conjunto de capas y taladros')
        with ZipFile(out,'x',ZIP_DEFLATED) as z:
            for n,data in layers.items(): z.writestr(n,data)
        with ZipFile(out) as z:
            if z.testzip(): raise ValueError('CRC del ZIP')
if __name__=='__main__':
    export(Path(sys.argv[1]) if len(sys.argv)>1 else Path('Codol_nuevo_RS274X.zip'))
