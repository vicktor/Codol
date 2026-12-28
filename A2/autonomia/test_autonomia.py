"""Datos sintéticos en directorios temporales. Ninguna prueba usa una batería."""
import json
from pathlib import Path
import tempfile
import unittest

import analizar as a
from presupuesto import escenario


class Autonomia(unittest.TestCase):
    def setUp(self):
        temporal = tempfile.TemporaryDirectory()
        self.addCleanup(temporal.cleanup)
        self.ruta = Path(temporal.name)
        self.energia = self.ruta/"consumo.csv"
        self.voz = self.ruta/"eventos.csv"
        self.d = {"origen":"SIMULACION", "error_relativo_pct":1, "error_absoluto_mA":0.1,
                  "minimo_pack_V":3.1, "capacidad_nominal_mAh":2500}

    def emisiones(self, ausentes=(), extras=(), omitir=None, demora=150):
        pares = []
        for i in range(216):
            fin = i*a.VENTANA + 100_000
            if i != omitir:
                pares.append((fin, "fin_frase"))
            if i not in ausentes:
                pares.append((fin+demora, "kws"))
        pares.extend((x, "kws") for x in extras)
        self.voz.write_text("tiempo_ms,tipo\n"+"".join(f"{t},{e}\n" for t,e in sorted(pares)))
        return a.voz(self.voz)

    def test_sin_placa_no_hay_ensayo(self):
        for origen in ("SIMULACION", "PLANTILLA", "BANCO"):
            self.d["origen"] = origen
            (self.ruta/"ensayo.json").write_text(json.dumps(self.d))
            with self.assertRaises(ValueError):
                a.analizar(self.ruta)

    def test_media_ponderada_72h(self):
        with self.energia.open("w") as f:
            f.write(",".join(a.INTERVALOS)+"\n")
            for t in range(0, a.FIN, 1000):
                f.write(f"{t},{t+250},10,3.8,0,0,0,0\n{t+250},{t+1000},30,3.7,0,0,0,0\n")
        carga, problemas = a.energia(self.energia, self.d)
        self.assertEqual(problemas,set())
        self.assertEqual(carga["mAh"],1800)
        self.assertEqual(carga["media_mA"],25)
        self.assertEqual(carga["mAh_con_error"],1825.2)
        self.assertEqual(carga["min_V"],3.7)

    def test_supera_presupuesto_por_error_y_hay_alarmas(self):
        with self.energia.open("w") as f:
            f.write(",".join(a.INTERVALOS)+"\n")
            f.write("0,1000,29.4,3.0,1,1,1,1\n")
            for t in range(1000,a.FIN,1000):
                f.write(f"{t},{t+1000},29.4,3.6,0,0,0,0\n")
        carga, problemas = a.energia(self.energia,self.d)
        self.assertLess(carga["mAh"],2125)
        self.assertEqual(problemas, {"usb","reinicio","fallo","perdida",
                                      "presupuesto_excedido","minimo_pack_infringido"})

    def test_registros_invalidos(self):
        for muestra in ("1,1000,20,3.7","0,1001,20,3.6","0,0,1,3.9",
                        "0,500,NaN,3.7","0,500,2,inf","0,500,-4,3.6"):
            self.energia.write_text(",".join(a.INTERVALOS)+f"\n{muestra},0,0,0,0\n")
            with self.subTest(muestra=muestra), self.assertRaisesRegex(ValueError, "fila 2"):
                a.energia(self.energia,self.d)

    def test_huecos_solapamientos_y_final_prematuro(self):
        for siguiente in ("", "900,1100,1,3.8,0,0,0,0", "1001,1100,1,3.8,0,0,0,0"):
            self.energia.write_text(",".join(a.INTERVALOS)+"\n0,1000,1,3.8,0,0,0,0\n"+siguiente)
            with self.assertRaises(ValueError):
                a.energia(self.energia,self.d)

    def test_duplicados_y_tolerancia(self):
        resultado, fallos = self.emisiones(extras=[100_151,100_152,200_000],ausentes=[0])
        self.assertFalse(fallos)
        self.assertEqual(resultado["falsas_72h"],2)
        self.assertEqual(resultado["aciertos"],216)
        self.assertEqual(resultado["p95_ms_desde_fin_frase"],150)
        for demora in (-300,1500):
            self.assertFalse(self.emisiones(demora=demora)[1])
        for demora in (-301,1501):
            self.assertEqual(self.emisiones(demora=demora)[0]["aciertos"],0)

    def test_deteccion_y_falsas(self):
        self.assertEqual(self.emisiones([3,4,5])[1], {"hora_sin_aciertos"})
        self.assertEqual(self.emisiones(range(0,22,2))[1], {"acierto_inferior_95_pct"})
        self.assertEqual(self.emisiones(extras=[1,2,3,4])[1], {"exceso_falsas_activaciones"})
        with self.assertRaises(ValueError):
            self.emisiones(omitir=40)

    def test_presupuesto(self):
        self.assertEqual(escenario(24,60,220,60,60,2500)[1],2006.4)
        self.assertAlmostEqual(escenario(25,60,220,0,0,2500)[4],85)
        with self.assertRaises(ValueError):
            escenario(1,60,220,3599,60,2500)


if __name__ == "__main__":
    unittest.main()
