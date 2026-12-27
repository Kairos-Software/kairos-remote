"""Altas simultáneas reales contra PostgreSQL (hilos con conexiones propias)."""
import random
import secrets
import threading

from django.db import close_old_connections, connection
from django.test import TransactionTestCase

from dispositivos import servicios
from dispositivos.models import Equipo


def en_paralelo(funciones):
    barrera = threading.Barrier(len(funciones))
    resultados, errores = [None] * len(funciones), []

    def ejecutar(i, funcion):
        try:
            barrera.wait()
            resultados[i] = funcion()
        except Exception as e:  # se informa en la prueba
            errores.append(e)
        finally:
            connection.close()

    hilos = [threading.Thread(target=ejecutar, args=(i, f)) for i, f in enumerate(funciones)]
    for h in hilos:
        h.start()
    for h in hilos:
        h.join()
    close_old_connections()
    return resultados, errores


class ConcurrenciaTests(TransactionTestCase):
    def test_misma_instalacion_simultanea_recibe_un_solo_id(self):
        token = secrets.token_bytes(32)
        resultados, errores = en_paralelo([lambda: servicios.alta(token, {}, '127.0.0.1')] * 12)
        self.assertEqual(errores, [])
        self.assertEqual(len({equipo.codigo for equipo, _ in resultados}), 1)
        self.assertEqual(sum(1 for _, nuevo in resultados if nuevo), 1)
        self.assertEqual(Equipo.objects.count(), 1)

    def test_muchas_instalaciones_simultaneas_reciben_ids_distintos(self):
        resultados, errores = en_paralelo(
            [lambda: servicios.alta(secrets.token_bytes(32), {}, '127.0.0.1') for _ in range(40)])
        self.assertEqual(errores, [])
        self.assertEqual(len({equipo.codigo for equipo, _ in resultados}), 40)
        self.assertEqual(Equipo.objects.count(), 40)

    def test_colisiones_forzadas_en_paralelo(self):
        # Solo 8 códigos posibles para 8 instalaciones: casi todas chocan y deben reintentar.
        pozo = [100000000 + i for i in range(8)]
        generar = lambda: random.choice(pozo)  # noqa: E731
        resultados, errores = en_paralelo(
            [lambda: servicios.alta(secrets.token_bytes(32), {}, '127.0.0.1', generar=generar) for _ in range(8)])
        self.assertEqual(errores, [])
        self.assertEqual(sorted(e.codigo for e, _ in resultados), pozo)
