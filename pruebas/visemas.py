"""Vídeo de referencia de Pelusa con audio sintético local y el mismo motor C del Mac.

Desde la raíz, python3 -B pruebas/visemas.py. Requiere eSpeak NG (espeakng-loader),
NumPy, FFmpeg y cc. Sin micrófono, altavoz, claves ni conexión a la red.
"""
import ctypes as C
from pathlib import Path
import subprocess
import sys
import tempfile
import wave
import numpy as np
from validar_voces import Synth

ROOT = Path(__file__).resolve().parents[1]
MAIN = ROOT / 'firmware/main'
OUTPUT = ROOT / 'firmware/graficos/Pelusa-voz.mp4'


def synthesize():
    tts = Synth()
    pcm = []
    for line in ['¡Hola! Soy Pelusa.', 'Fíjate en mi boca.', 'A, e, i, o, u.', '¡Un abrazo!']:
        tts.data = []
        text = line.encode()
        api = tts.lib
        if (api.espeak_SetVoiceByName(b'es+f3') or
                api.espeak_SetParameter(1, 150, 0) or
                api.espeak_SetParameter(3, 60, 0) or
                api.espeak_Synth(text, len(text)+1, 0, 1, 0, 1, None, None)):
            raise RuntimeError(f'eSpeak NG no pudo sintetizar {line!r}')
        raw = np.frombuffer(b''.join(tts.data), '<i2')
        pcm.append(np.interp(np.arange(0, len(raw)-1, tts.hz / 16000),
                             np.arange(len(raw)), raw))
    raw = np.concatenate(pcm)
    return np.pad(np.rint(raw * (19000/np.max(np.abs(raw)))).astype('<i2'), (5200, 3200))


def main():
    with tempfile.TemporaryDirectory() as d:
        path = Path(d)
        lib = path / 'face.so'
        subprocess.run(['cc', '-O2', '-std=c11', '-fPIC',
                        '-dynamiclib' if sys.platform == 'darwin' else '-shared',
                        MAIN/'face.c', MAIN/'viseme.c', '-lm', '-o', lib], check=True)
        render = C.CDLL(str(lib))
        render.codol_viseme.argtypes = [C.c_void_p, C.c_size_t]
        render.codol_viseme.restype = C.c_uint
        render.face_draw.argtypes = [C.c_void_p, C.c_int, C.c_uint32, C.c_uint, C.c_int]
        render.face_draw.restype = None
        render.face_draw_mouth.argtypes = [C.c_void_p, C.c_uint]
        render.face_draw_mouth.restype = None
        pcm = synthesize()
        with wave.open(str(path/'voz.wav'), 'wb') as audio:
            audio.setparams((1, 2, 16000, 0, 'NONE', ''))
            audio.writeframes(pcm.tobytes())
        frame = np.empty((480, 480), dtype='<u2')
        counts = np.zeros(9, dtype=int)
        level = 0.
        cmd = ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb565le',
               '-s', '480x480', '-r', '30', '-i', '-', '-i', path/'voz.wav',
               '-c:v', 'libx264', '-crf', '17', '-pix_fmt', 'yuv420p', '-c:a', 'aac',
               '-b:a', '64k', '-movflags', '+faststart', OUTPUT]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE) as encoder:
            for i in range((len(pcm)*30+15999)//16000):
                center = i*16000//30
                samples = pcm[max(0,center-400):center+400]
                mouth = render.codol_viseme(samples.ctypes.data, len(samples))
                counts[mouth] += 1
                rms = np.sqrt(np.mean(samples.astype(float)**2))
                target = np.clip((20*np.log10(max(1, rms)/32768)+60)*2, 0, 100)
                level += (target-level)*(.65 if target>level else .25)
                render.face_draw(frame.ctypes.data, 4, i*1000//30, int(level), 0)
                render.face_draw_mouth(frame.ctypes.data, mouth)
                encoder.stdin.write(frame.tobytes())
        if encoder.returncode:
            raise RuntimeError('No se pudo codificar el vídeo')
        print('Cuadros por boca, de 0 a 8', counts.tolist())
        print(OUTPUT)


if __name__ == '__main__':
    main()
