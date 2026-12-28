"""Generate lossless PNG previews directly from the firmware framebuffer."""
from pathlib import Path
import struct, subprocess, tempfile,zlib
base=Path(__file__).resolve().parents[1]
def chunk(tag,b):
    return struct.pack('>I',len(b))+tag+b+struct.pack('>I',zlib.crc32(tag+b))
def png(w,h,rows):
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',w,h,8,2,0,0,0))
            +chunk(b'IDAT',zlib.compress(b''.join(b'\0'+r for r in rows),9))+chunk(b'IEND',b''))
def main():
    with tempfile.TemporaryDirectory() as td:
        exe=td+'/faces'
        subprocess.run(['cc','-Imain','-std=c11','-Wall','-Wextra','-Werror','host/faces.c','main/face.c','-lm','-o',exe],cwd=base,check=True)
        data=subprocess.check_output([exe])
    assert len(data)==7*480*480*2
    dest=base/'graficos';dest.mkdir(exist_ok=True)
    colors=[bytes([(x>>11)*255//31,((x>>5)&63)*255//63,(x&31)*255//31]) for x in range(65536)]
    frames=[]
    for i,name in enumerate(['sueno','hola','escucha','piensa','habla','aprende','error']):
        rows=[]
        for j in range(480):
            offset=(480*i+j)*960
            rows.append(b''.join(colors[x] for x in struct.unpack_from('=480H',data,offset)))
        (dest/(name+'.png')).write_bytes(png(480,480,rows))
        frames.append(rows)
    out=[b''.join(frames[k][y] for k in (1,2,3,4)) for y in range(480)]
    (dest/'expresiones.png').write_bytes(png(1920,480,out))
if __name__=='__main__':main()
