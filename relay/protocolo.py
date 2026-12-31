"""Protocolo de aplicación Kairos (motor/PROTOCOLO.md) del lado del servidor.

Tramas de 8 bytes de cabecera ("KR", versión, tipo, longitud big-endian) y mensajes
Protocol Buffers de motor/proto/kairos.proto. Para no sumar dependencias, el formato de
Protocol Buffers se lee y escribe acá con lo mínimo: enteros (varint) y bytes. Las reglas de
validación son las mismas que aplica el motor C++ (motor/src/messages.cpp).
"""
import enum
import struct

MAGIA = b'KR'
VERSION = 1
CABECERA = 8
MAX_CARGA = 4 * 1024 * 1024
TAM_SESION = 16
TAM_TOKEN = 32
TAM_PRUEBA = 32
MAX_TEXTO_INPUT = 64
MAX_PORTAPAPELES = 262144

PERM_VER = 1
PERM_CONTROL = 2
PERM_PORTAPAPELES = 4
PERM_ARCHIVOS = 8
PERM_TODOS = 31

FUNCION_FLUJO = 1
FUNCION_ARCHIVOS = 2
FUNCION_CHAT = 4
FUNCION_MONITORES = 8
FUNCION_PRIVACIDAD = 16
FUNCION_SISTEMA = 32
FUNCIONES_CONOCIDAS = (FUNCION_FLUJO | FUNCION_ARCHIVOS | FUNCION_CHAT |
                       FUNCION_MONITORES | FUNCION_PRIVACIDAD | FUNCION_SISTEMA)
MAX_ESCRITORIO = 192
MAX_CHAT = 8000
MAX_BLOQUE = 32768


class Tipo(enum.IntEnum):
    HELLO = 1
    SESSION_REQUEST = 2
    SESSION_ACCEPT = 3
    SESSION_REJECT = 4
    VIDEO = 5
    CLOSE = 6
    WELCOME = 7
    PING = 8
    INPUT = 9
    CLIPBOARD = 10
    VIDEO_ACK = 11
    CURSOR = 12
    CHAT = 13
    FILE = 14
    MONITORS = 15
    PRIVACY = 16
    SYSTEM = 17


ESCRITORIO = {Tipo.MONITORS: FUNCION_MONITORES, Tipo.PRIVACY: FUNCION_PRIVACIDAD, Tipo.SYSTEM: FUNCION_SISTEMA}


class Rechazo(enum.IntEnum):
    SIN_MOTIVO = 0
    RECHAZADA = 1
    SIN_RESPUESTA = 2
    OCUPADO = 3
    BLOQUEADO = 4
    NO_CONECTADO = 5
    CLAVE_INCORRECTA = 6


class Cierre(enum.IntEnum):
    SIN_MOTIVO = 0
    USUARIO = 1
    PERMISO_REVOCADO = 2
    ERROR = 3


class Evento(enum.IntEnum):
    """InputEvent.Kind de kairos.proto."""
    MOVER = 1
    BAJAR = 2
    SUBIR = 3
    RUEDA = 4
    TECLA_ABAJO = 5
    TECLA_ARRIBA = 6
    TEXTO = 7


class Plataforma(enum.IntEnum):
    """SessionAccept.platform (entrada 038)."""
    SIN_INDICAR = 0
    WINDOWS = 1
    ANDROID = 2


class ErrorProtocolo(Exception):
    """Entrada que no respeta el protocolo: se corta la conexión."""


# ---- Tramas ------------------------------------------------------------------------

def cabecera(tipo: int, longitud: int) -> bytes:
    if tipo not in Tipo.__members__.values() or not 0 <= longitud <= MAX_CARGA:
        raise ValueError('cabecera inválida')
    return MAGIA + bytes((VERSION, tipo)) + struct.pack('>I', longitud)


def trama(tipo: int, carga: bytes = b'') -> bytes:
    return cabecera(tipo, len(carga)) + carga


def leer_cabecera(datos: bytes):
    """(tipo, longitud) de una cabecera completa de 8 bytes."""
    if len(datos) != CABECERA or datos[:2] != MAGIA:
        raise ErrorProtocolo('marca inválida')
    if datos[2] != VERSION:
        raise ErrorProtocolo('versión no soportada')
    tipo = datos[3]
    if not Tipo.HELLO <= tipo <= Tipo.SYSTEM:
        raise ErrorProtocolo('tipo de trama desconocido')
    longitud = struct.unpack('>I', datos[4:8])[0]
    if longitud > MAX_CARGA:
        raise ErrorProtocolo('trama demasiado grande')
    return Tipo(tipo), longitud


# ---- Protocol Buffers mínimo ----------------------------------------------------------

def _varint(valor: int) -> bytes:
    if valor < 0 or valor >= 1 << 64:
        raise ValueError('varint fuera de rango')
    salida = bytearray()
    while True:
        byte = valor & 0x7F
        valor >>= 7
        if valor:
            salida.append(byte | 0x80)
        else:
            salida.append(byte)
            return bytes(salida)


def _leer_varint(datos: bytes, i: int):
    valor = 0
    for desplazamiento in range(0, 70, 7):
        if i >= len(datos):
            raise ErrorProtocolo('varint truncado')
        byte = datos[i]
        i += 1
        valor |= (byte & 0x7F) << desplazamiento
        if not byte & 0x80:
            if valor >= 1 << 64:
                raise ErrorProtocolo('varint fuera de rango')
            return valor, i
    raise ErrorProtocolo('varint demasiado largo')


def campos(datos: bytes, *, enteros=()) -> dict:
    """{número de campo: último valor} (en proto3 el último valor de un escalar es el que vale).

    Enteros como int, bytes y textos como bytes. Los campos desconocidos de tipo fijo se
    saltean. Los números indicados en enteros solo admiten varint, nunca un tipo fijo.
    """
    resultado = {}
    i = 0
    while i < len(datos):
        clave, i = _leer_varint(datos, i)
        numero, tipo = clave >> 3, clave & 7
        if numero == 0 or numero > 536870911:
            raise ErrorProtocolo('número de campo inválido')
        if tipo != 0 and numero in enteros:
            raise ErrorProtocolo('se esperaba un entero')
        if tipo == 0:
            valor, i = _leer_varint(datos, i)
        elif tipo == 2:
            largo, i = _leer_varint(datos, i)
            if largo > len(datos) - i:
                raise ErrorProtocolo('campo truncado')
            valor = datos[i:i + largo]
            i += largo
        elif tipo == 1 or tipo == 5:
            largo = 8 if tipo == 1 else 4
            if largo > len(datos) - i:
                raise ErrorProtocolo('campo truncado')
            valor = None
            i += largo
        else:
            raise ErrorProtocolo('tipo de campo no soportado')
        if valor is not None:
            resultado[numero] = (tipo, valor)
    return resultado


def codificar(*pares) -> bytes:
    """Arma un mensaje con pares (número, valor). Omite ceros y vacíos, como proto3."""
    salida = bytearray()
    for numero, valor in pares:
        if isinstance(valor, bool):
            valor = int(valor)
        if isinstance(valor, int):
            if valor:
                salida += _varint(numero << 3) + _varint(valor)
        else:
            if isinstance(valor, str):
                valor = valor.encode('utf-8')
            if valor:
                salida += _varint(numero << 3 | 2) + _varint(len(valor)) + valor
    return bytes(salida)


def _entero(c: dict, numero: int, maximo: int = (1 << 32) - 1) -> int:
    tipo, valor = c.get(numero, (0, 0))
    if tipo != 0:
        raise ErrorProtocolo('se esperaba un entero')
    if valor > maximo:
        raise ErrorProtocolo('entero fuera de rango')
    return valor


def _bytes(c: dict, numero: int) -> bytes:
    tipo, valor = c.get(numero, (2, b''))
    if tipo != 2:
        raise ErrorProtocolo('se esperaban bytes')
    return valor


def _sesion(c: dict) -> bytes:
    sesion = _bytes(c, 1)
    if len(sesion) != TAM_SESION or not any(sesion):
        raise ErrorProtocolo('identificador de sesión inválido')
    return sesion


def _texto(c: dict, numero: int, maximo: int) -> str:
    crudo = _bytes(c, numero)
    if len(crudo) > maximo:
        raise ErrorProtocolo('texto demasiado largo')
    try:
        return crudo.decode('utf-8')
    except UnicodeDecodeError as error:
        raise ErrorProtocolo('texto con UTF-8 inválido') from error


def codigo_valido(codigo: int) -> bool:
    return 100000000 <= codigo <= 999999999


def recortar_utf8(texto: str, maximo: int) -> str:
    """Recorta a maximo bytes sin partir un carácter."""
    crudo = texto.encode('utf-8')[:maximo]
    return crudo.decode('utf-8', errors='ignore')


# ---- Mensajes ------------------------------------------------------------------------

KR_CAP_MULTI_SESSION = 1


def leer_hello(carga: bytes):
    """(versión del protocolo, token de 32 bytes, versión de la app, capacidades conocidas)."""
    c = campos(carga, enteros=(4,))
    token = _bytes(c, 2)
    if len(token) != TAM_TOKEN or not any(token):
        raise ErrorProtocolo('token inválido')
    return _entero(c, 1), token, _texto(c, 3, 32), _entero(c, 4) & KR_CAP_MULTI_SESSION


def hello(token: bytes, version_app: str = '', version=VERSION, capabilities=0) -> bytes:
    if not isinstance(capabilities, int) or not 0 <= capabilities < 2**32:
        raise ValueError('capacidades inválidas')
    return codificar((1, version), (2, token), (3, version_app), (4, capabilities))


def welcome(codigo: int, ping: int) -> bytes:
    if not codigo_valido(codigo) or not 5 <= ping <= 300:
        raise ValueError('welcome inválido')
    return codificar((1, codigo), (2, ping))


def leer_welcome(carga: bytes):
    c = campos(carga)
    codigo, ping = _entero(c, 1), _entero(c, 2)
    if not codigo_valido(codigo) or not 5 <= ping <= 300:
        raise ErrorProtocolo('welcome inválido')
    return codigo, ping


def leer_solicitud(carga: bytes):
    """(sesión, ID de destino, permisos, nombre del técnico, prueba de acceso, funciones conocidas)."""
    c = campos(carga, enteros=(6,))
    sesion = _sesion(c)
    destino = _entero(c, 2)
    permisos = _entero(c, 3)
    if not codigo_valido(destino):
        raise ErrorProtocolo('ID de destino inválido')
    if permisos == 0 or permisos & ~PERM_TODOS:
        raise ErrorProtocolo('permisos inválidos')
    prueba = _bytes(c, 5)
    if prueba and len(prueba) != TAM_PRUEBA:
        raise ErrorProtocolo('prueba de acceso inválida')
    return sesion, destino, permisos, _texto(c, 4, 64), prueba, _entero(c, 6) & FUNCIONES_CONOCIDAS


def solicitud(sesion: bytes, destino: int, permisos: int, tecnico: str, prueba: bytes = b'',
              funciones: int = 0) -> bytes:
    return codificar((1, sesion), (2, destino), (3, permisos), (4, recortar_utf8(tecnico, 64)),
                     (5, prueba), (6, funciones))


def prueba_acceso(clave: str, destino: int) -> bytes:
    """SessionRequest.access_proof (motor/PROTOCOLO.md, entrada 037)."""
    import hashlib
    return hashlib.pbkdf2_hmac('sha256', clave.encode('utf-8'), f'kairos-remote/acceso/v1/{destino}'.encode(),
                               100000, TAM_PRUEBA)


def leer_aceptacion(carga: bytes):
    """(sesión, permisos, plataforma, funciones conocidas). Una plataforma desconocida se lee como SIN_INDICAR."""
    c = campos(carga, enteros=(4,))
    sesion = _sesion(c)
    permisos = _entero(c, 2)
    if permisos == 0 or permisos & ~PERM_TODOS:
        raise ErrorProtocolo('permisos inválidos')
    plataforma = _entero(c, 3, (1 << 64) - 1)
    plataforma = Plataforma(plataforma) if plataforma <= max(Plataforma) else Plataforma.SIN_INDICAR
    return sesion, permisos, plataforma, _entero(c, 4) & FUNCIONES_CONOCIDAS


def aceptacion(sesion: bytes, permisos: int, plataforma: int = 0, funciones: int = 0, nombre='') -> bytes:
    return codificar((1, sesion), (2, permisos), (3, int(plataforma)), (4, funciones),
                     (5, recortar_utf8(nombre, 128)))


def leer_rechazo(carga: bytes):
    c = campos(carga)
    sesion = _sesion(c)
    motivo = _entero(c, 2)
    if motivo > max(Rechazo):
        raise ErrorProtocolo('motivo de rechazo desconocido')
    return sesion, Rechazo(motivo)


def rechazo(sesion: bytes, motivo: int) -> bytes:
    return codificar((1, sesion), (2, int(motivo)))


def leer_cierre(carga: bytes):
    c = campos(carga)
    sesion = _sesion(c)
    motivo = _entero(c, 2)
    if motivo > max(Cierre):
        raise ErrorProtocolo('motivo de cierre desconocido')
    return sesion, Cierre(motivo)


def cierre(sesion: bytes, motivo: int) -> bytes:
    return codificar((1, sesion), (2, int(motivo)))


def leer_video(carga: bytes):
    """(sesión, es fotograma clave). El contenido se reenvía tal como llegó."""
    c = campos(carga)
    sesion = _sesion(c)
    ancho, alto = _entero(c, 3), _entero(c, 4)
    if not 0 < ancho <= 8192 or not 0 < alto <= 8192 or not _bytes(c, 6):
        raise ErrorProtocolo('fotograma inválido')
    return sesion, bool(_entero(c, 5, 1))


def video(sesion: bytes, secuencia: int, ancho: int, alto: int, clave: bool, datos: bytes) -> bytes:
    return codificar((1, sesion), (2, secuencia), (3, ancho), (4, alto), (5, clave), (6, datos))


def leer_video_ack(carga: bytes):
    """(sesión, secuencia del último fotograma dibujado por el técnico)."""
    c = campos(carga, enteros=(2,))
    return _sesion(c), _entero(c, 2, (1 << 64) - 1)


def video_ack(sesion: bytes, secuencia: int) -> bytes:
    return codificar((1, sesion), (2, secuencia))


def leer_cursor(carga: bytes):
    """(sesión, forma, x, y, visible). Las coordenadas se normalizan al intervalo 0..65535."""
    c = campos(carga, enteros=(2, 3, 4, 5))
    return _sesion(c), _entero(c, 2, 15), _entero(c, 3, 65535), _entero(c, 4, 65535), bool(_entero(c, 5, 1))


def cursor(sesion: bytes, forma: int, x: int, y: int, visible: bool) -> bytes:
    return codificar((1, sesion), (2, forma), (3, x), (4, y), (5, visible))


def _zigzag(valor: int) -> int:
    return (valor << 1) ^ (valor >> 31)


def _de_zigzag(valor: int) -> int:
    return (valor >> 1) ^ -(valor & 1)


def leer_input(carga: bytes):
    """(sesión, tipo de evento). Mismas reglas que el motor: lo fuera de rango se rechaza."""
    c = campos(carga)
    sesion = _sesion(c)
    tipo = _entero(c, 2)
    if not Evento.MOVER <= tipo <= Evento.TEXTO:
        raise ErrorProtocolo('evento desconocido')
    x, y, boton, tecla = _entero(c, 3), _entero(c, 4), _entero(c, 5), _entero(c, 7)
    rueda = _de_zigzag(_entero(c, 6))
    if x > 65535 or y > 65535:
        raise ErrorProtocolo('coordenadas fuera de rango')
    if tipo in (Evento.BAJAR, Evento.SUBIR) and not 1 <= boton <= 3:
        raise ErrorProtocolo('botón inválido')
    if tipo == Evento.RUEDA and not (rueda and -1200 <= rueda <= 1200):
        raise ErrorProtocolo('rueda fuera de rango')
    if tipo in (Evento.TECLA_ABAJO, Evento.TECLA_ARRIBA) and not 1 <= tecla <= 254:
        raise ErrorProtocolo('tecla inválida')
    if tipo == Evento.TEXTO and not _texto(c, 8, MAX_TEXTO_INPUT):
        raise ErrorProtocolo('texto vacío')
    return sesion, Evento(tipo)


def input_evento(sesion: bytes, tipo: int, x=0, y=0, boton=0, rueda=0, tecla=0, texto='') -> bytes:
    return codificar((1, sesion), (2, int(tipo)), (3, x), (4, y), (5, boton), (6, _zigzag(rueda)), (7, tecla),
                     (8, texto))


def leer_portapapeles(carga: bytes):
    """(sesión, texto)."""
    c = campos(carga)
    return _sesion(c), _texto(c, 2, MAX_PORTAPAPELES)


def portapapeles(sesion: bytes, texto: str) -> bytes:
    return codificar((1, sesion), (2, texto))


def leer_chat(carga: bytes):
    c = campos(carga)
    texto = _texto(c, 2, MAX_CHAT)
    if not 1 <= len(texto) <= 2000 or '\0' in texto:
        raise ErrorProtocolo('mensaje de chat inválido')
    return _sesion(c), texto


def leer_archivo(carga: bytes):
    """El relay solo comprueba el sobre. La app valida los nombres, el orden y el SHA."""
    c = campos(carga, enteros=(2, 3, 4, 6))
    if not _entero(c, 2) or not 1 <= _entero(c, 3) <= 7 or len(_bytes(c, 5)) > MAX_BLOQUE:
        raise ErrorProtocolo('mensaje de archivo inválido')
    _entero(c, 4, 1 << 31)
    _entero(c, 6)
    return _sesion(c)


def leer_escritorio(tipo, carga):
    """Devuelve sesión, operación, índice, revisión y cantidad de pantallas."""
    if len(carga) > MAX_ESCRITORIO:
        raise ErrorProtocolo('mensaje de escritorio demasiado largo')
    c = campos(carga, enteros=(2, 3, 4))
    op, indice, revision, rects = _entero(c, 2), _entero(c, 3, 16), _entero(c, 4), _bytes(c, 5)
    cantidad = len(rects) // 8
    if tipo == Tipo.MONITORS:
        if not revision or op not in (1, 2) or len(rects) % 8 or cantidad > 16:
            raise ErrorProtocolo('lista de monitores inválida')
        if op == 1:
            if not cantidad or indice > cantidad or rects[:4] != bytes(4):
                raise ErrorProtocolo('monitor principal o índice inválido')
            for x, y, derecha, abajo in struct.iter_unpack('>hhhh', rects):
                if x >= derecha or y >= abajo:
                    raise ErrorProtocolo('rectángulo vacío o invertido')
        elif rects:
            raise ErrorProtocolo('selección con rectángulos')
    elif (indice or revision or rects or
          not (tipo == Tipo.PRIVACY and 3 <= op <= 9 or tipo == Tipo.SYSTEM and 10 <= op <= 14)):
        raise ErrorProtocolo('acción de escritorio inválida')
    return _sesion(c), op, indice, revision, cantidad
