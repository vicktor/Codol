"""Resultados sintéticos del analizador para comprobar decisiones A/B."""
from pathlib import Path
import unittest
from unittest.mock import patch

import halo_ab


def informe(modo, fecha, carga):
    return {
        "metadatos_declarados": {
            "placa": "A2", "pack": "ejemplo", "capacidad_nominal_mAh": 2500,
            "minimo_pack_V": 3.1, "modelo_hola_codol": "perfil",
            "instrumento_y_calibracion": "simulado", "perfil_y_ambiente": "prueba",
            "error_relativo_pct": 1, "error_absoluto_mA": 0.1,
            "halo": modo, "inicio_utc": fecha, "interaccion_ms": 216 * 20000,
        },
        "palabra": {"aciertos": 216, "falsas_72h": 0},
        "consumo": {"mAh": carga, "mAh_con_error": 1.01 * carga + 7.2},
        "incumplimientos": ["presupuesto_excedido"] if 1.01*carga + 7.2 > 2125 else [],
    }


class HaloAB(unittest.TestCase):
    def setUp(self):
        self.a = informe("1.2.4", "2026-01-01T00:00:00Z", 2000)
        self.b = informe("adaptativo_30", "2026-01-04T00:00:00Z", 1900)

    def evaluar(self, calendario=100000):
        with patch.object(halo_ab, "analizar", side_effect=[self.a, self.b]), \
             patch.object(halo_ab, "registros", side_effect=[
                 [(2, ("100000", "fin_frase")), (3, ("100090", "kws"))],
                 [(2, (str(calendario), "fin_frase")), (3, ("100130", "kws"))],
             ]):
            return halo_ab.comparar(Path("A"), Path("B"))

    def test_descuento_conservador_de_error(self):
        r = self.evaluar()
        self.assertEqual(r["comparacion_de_carga"], "sin_aumento")
        self.assertEqual(r["delta_mAh"], -100)
        self.assertAlmostEqual(r["intervalo_delta_mAh"][1], -46.6, places=4)
        self.assertTrue(r["cumple_criterios_72h_candidato"])

    def test_72h_aun_con_aumento(self):
        self.a["consumo"] = {"mAh": 1800, "mAh_con_error": 1825.2}
        r = self.evaluar()
        self.assertEqual(r["comparacion_de_carga"], "aumento")
        self.assertTrue(r["cumple_criterios_72h_candidato"])

    def test_ahorro_insuficiente_para_72h(self):
        self.a = informe("1.2.4", "2026-01-01T00:00:00Z", 2300)
        self.b = informe("adaptativo_30", "2026-01-04T00:00:00Z", 2200)
        r = self.evaluar()
        self.assertEqual(r["comparacion_de_carga"], "sin_aumento")
        self.assertFalse(r["cumple_criterios_72h_candidato"])

    def test_solape_de_errores(self):
        self.b = informe("adaptativo_30", "2026-01-04T00:00:00Z", 1999)
        self.assertEqual(self.evaluar()["comparacion_de_carga"], "inconcluso")

    def test_comparacion_invalida(self):
        with self.assertRaisesRegex(ValueError, "calendario"):
            self.evaluar(100500)
        datos = self.b["metadatos_declarados"]
        for clave, valor in (("pack", "otro"), ("perfil_y_ambiente", "otro"),
                             ("halo", "1.2.4"), ("inicio_utc", "2026-01-03T23:59:59Z"),
                             ("interaccion_ms", 0)):
            with self.subTest(clave=clave), patch.dict(datos, {clave: valor}), self.assertRaises(ValueError):
                self.evaluar()

    def test_no_premia_menos_uso_o_errores(self):
        for grupo, clave, valor in (("palabra", "aciertos", 214),
                                    ("metadatos_declarados", "interaccion_ms", 2000)):
            with patch.dict(self.b[grupo], {clave: valor}):
                self.assertEqual(self.evaluar()["comparacion_de_carga"], "no_comparable")
        self.b["incumplimientos"] = ["perdida"]
        self.assertEqual(self.evaluar()["comparacion_de_carga"], "no_comparable")


if __name__ == "__main__":
    unittest.main()
