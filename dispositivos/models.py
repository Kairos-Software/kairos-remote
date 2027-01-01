"""Modelos de clientes y equipos.

Un Equipo es una instalación de Kairos Remote. Se crea solo, cuando la app se da de alta
(POST /api/v1/enroll). Su ID público (`codigo`, 9 cifras) es único e inmutable.
La baja conserva el ID. Solo la eliminación definitiva lo libera.
"""
import re
import secrets
import uuid

from django.conf import settings
from django.core.validators import MaxValueValidator, MinValueValidator
from django.db import IntegrityError, models, transaction
from django.utils import timezone


class Cliente(models.Model):
    numero = models.PositiveIntegerField('número de cliente', unique=True, editable=False)
    apellido = models.CharField(max_length=120, blank=True)
    nombre = models.CharField(max_length=120, blank=True)
    familia = models.CharField('apellido de la familia', max_length=120, blank=True)
    direccion = models.CharField('dirección', max_length=200, blank=True)
    provincia = models.CharField(max_length=100, blank=True)
    pais = models.CharField('país', max_length=100, default='Argentina', blank=True)
    celular = models.CharField('celular / WhatsApp', max_length=40, blank=True)
    correo = models.EmailField(blank=True)
    notas = models.TextField('notas', blank=True)
    creado = models.DateTimeField('creado', auto_now_add=True)
    # Entrada 051: quien lo creó. Solo él y los administradores lo ven. Vacío: solo los administradores.
    propietario = models.ForeignKey(settings.AUTH_USER_MODEL, verbose_name='usuario', null=True, blank=True,
                                    on_delete=models.SET_NULL, related_name='clientes')

    class Meta:
        ordering = ['apellido', 'nombre', 'numero']
        constraints = [models.CheckConstraint(condition=models.Q(numero__range=(100000, 999999)),
                                              name='cliente_numero_6_cifras')]
        verbose_name = 'cliente'
        verbose_name_plural = 'clientes'

    def __str__(self):
        return f'{self.nombre_completo} · {self.numero}'

    @property
    def nombre_completo(self):
        return ', '.join(filter(None, (self.apellido, self.nombre)))

    @property
    def whatsapp(self):
        return re.sub('[^0-9]', '', self.celular)

    def save(self, *args, **kwargs):
        if not self._state.adding or self.numero is not None:
            return super().save(*args, **kwargs)
        for _ in range(64):
            self.numero = 100000 + secrets.randbelow(900000)
            try:
                with transaction.atomic():
                    return super().save(*args, **kwargs)
            except IntegrityError:
                if not Cliente.objects.filter(numero=self.numero).exists():
                    raise
        raise IntegrityError('No se pudo asignar un número de cliente.')


def online_cutoff(now):
    return now - timezone.timedelta(seconds=settings.KAIROS['ONLINE_SEGUNDOS'])


class EquipoQuerySet(models.QuerySet):
    def activos(self):
        return self.filter(baja__isnull=True)

    def en_linea(self):
        return self.filter(ultima_senal__gte=online_cutoff(timezone.now()))


class Equipo(models.Model):
    SISTEMAS = [('windows', 'Windows'), ('android', 'Android')]
    ARQUITECTURAS = [('x86', 'x86 (32 bits)'), ('x64', 'x64 (64 bits)'), ('arm', 'ARM (32 bits)'),
                     ('arm64', 'ARM64'), ('x86_64', 'x86_64')]

    id = models.UUIDField(primary_key=True, default=uuid.uuid4, editable=False)
    # SHA-256 del token que generó la app. El token en claro nunca se guarda.
    token_hash = models.BinaryField(max_length=32, unique=True, editable=False)
    codigo = models.PositiveIntegerField('ID', unique=True, editable=False)
    alta = models.DateTimeField('alta', auto_now_add=True)
    baja = models.DateTimeField('baja', null=True, blank=True)

    # Datos técnicos: los informa la app en el alta y en cada señal.
    nombre_equipo = models.CharField('nombre del equipo', max_length=128, blank=True)
    sistema = models.CharField('sistema', max_length=16, choices=SISTEMAS, blank=True)
    version_sistema = models.CharField('versión del sistema', max_length=128, blank=True)
    arquitectura = models.CharField('arquitectura', max_length=8, choices=ARQUITECTURAS, blank=True)
    version_kairos = models.CharField('versión de Kairos', max_length=32, blank=True)
    procesador = models.CharField(max_length=128, blank=True)
    memoria = models.CharField(max_length=32, blank=True)
    # Hardware detallado (entrada 032): lo informa la app; lo ve el Gestor de IDs.
    fabricante = models.CharField('fabricante', max_length=64, blank=True)
    modelo = models.CharField('modelo', max_length=128, blank=True)
    usuario_actual = models.CharField('usuario que ejecuta la app', max_length=64, blank=True)
    # Lista de nombres de las cuentas del sistema (Windows). Android no la informa.
    usuarios = models.JSONField('usuarios del sistema', default=list, blank=True)
    # [{"modelo", "bus", "capacidad", "particiones": [{"unidad", "etiqueta", "sistema_archivos",
    #   "total", "libre"}]}], validado en api/views.py.
    discos = models.JSONField('discos', default=list, blank=True)
    # Entrada 054: número de serie y de parte (SKU) que informa el firmware del equipo (SMBIOS en Windows),
    # versiones de Microsoft Office instaladas y si la app arranca sola con el sistema (None = la app no lo informa).
    numero_serie = models.CharField('número de serie informado', max_length=128, blank=True)
    numero_parte = models.CharField('número de parte informado', max_length=128, blank=True)
    office = models.CharField('Microsoft Office', max_length=255, blank=True)
    inicio_automatico = models.BooleanField('inicia con el sistema', null=True, blank=True)
    # Entrada 056: el equipo tiene contraseña de «Acceso sin confirmación» configurada (None = no lo informa).
    acceso_configurado = models.BooleanField('acceso con contraseña configurado', null=True, blank=True)
    # Lo escribe el relay: desde cuándo el equipo está conectado al servicio de sesiones.
    relay_conectado = models.DateTimeField('conectado al relay desde', null=True, blank=True)
    relay_ip = models.GenericIPAddressField('IP en el relay', null=True, blank=True)
    ultima_senal = models.DateTimeField('última señal', null=True, blank=True)
    en_linea_desde = models.DateTimeField('en línea desde', null=True, blank=True)
    bateria = models.PositiveSmallIntegerField('batería', null=True, blank=True, validators=[MaxValueValidator(100)])
    cargando = models.BooleanField(null=True, blank=True)
    ultima_ip = models.GenericIPAddressField('última IP', null=True, blank=True)

    # Datos manuales de la ficha. La señal de la app nunca los pisa.
    alias = models.CharField('alias', max_length=120, blank=True)
    cliente = models.ForeignKey(Cliente, verbose_name='cliente', null=True, blank=True,
                                on_delete=models.SET_NULL, related_name='equipos')
    # Entrada 048: «cuenta» es a quién se agregó el equipo (Mis equipos, a pedido explícito); «sesion_cuenta»
    # es con qué usuario se inició sesión en la app de este equipo. Iniciar sesión ya no agrega el equipo.
    cuenta = models.ForeignKey(settings.AUTH_USER_MODEL, null=True, blank=True, on_delete=models.SET_NULL,
                               related_name='equipos_vinculados', editable=False)
    sesion_cuenta = models.ForeignKey(settings.AUTH_USER_MODEL, verbose_name='sesión iniciada en la app', null=True,
                                      blank=True, on_delete=models.SET_NULL, related_name='equipos_con_sesion',
                                      editable=False)
    tipo = models.CharField('tipo de equipo', max_length=16, blank=True, choices=[
        ('pc', 'PC de escritorio'), ('notebook', 'Notebook'), ('all_in_one', 'All-in-one'),
        ('servidor', 'Servidor'), ('celular', 'Celular'), ('tablet', 'Tablet'), ('otro', 'Otro')])
    marca = models.CharField(max_length=128, blank=True)
    modelo_manual = models.CharField('modelo', max_length=128, blank=True)
    serie = models.CharField('número de serie', max_length=128, blank=True)
    parte = models.CharField('número de parte', max_length=128, blank=True)
    usuario_cifrado = models.BinaryField(blank=True, default=bytes)
    remoto_cifrado = models.BinaryField(blank=True, default=bytes)

    objects = EquipoQuerySet.as_manager()

    class Meta:
        verbose_name = 'equipo'
        verbose_name_plural = 'equipos'
        permissions = [('dar_baja_equipo', 'Puede dar de baja o reactivar equipos'),
                       ('ver_contrasenas', 'Puede ver las contraseñas de equipos')]
        constraints = [
            models.CheckConstraint(condition=models.Q(codigo__gte=100000000, codigo__lte=999999999),
                                   name='equipo_codigo_9_cifras'),
        ]
        indexes = [models.Index(fields=['ultima_senal']), models.Index(fields=['nombre_equipo'])]

    def __str__(self):
        return f'{self.codigo_formateado} · {self.alias or self.nombre_equipo or "sin nombre"}'

    @property
    def codigo_formateado(self):
        c = str(self.codigo)
        return f'{c[0:3]} {c[3:6]} {c[6:9]}'

    @property
    def resumen_discos(self):
        """Totales de las particiones informadas: capacidad, libre, usado y porcentaje usado."""
        total = libre = 0
        for d in self.discos or []:
            for p in d.get('particiones', []):
                total += p.get('total', 0)
                libre += p.get('libre', 0)
        usado = total - libre
        return {'cantidad': len(self.discos or []), 'total': total, 'libre': libre, 'usado': usado,
                'porcentaje': round(usado * 100 / total) if total else 0}

    @property
    def sistema_legible(self):
        """«Android 16» en vez de «16»: Android informa solo el número de versión (entrada 042)."""
        version = (self.version_sistema or '').strip()
        if self.sistema == 'android' and version and not version.lower().startswith('android'):
            return f'Android {version}'
        return version or self.get_sistema_display()

    @property
    def office_legible(self):
        """Entrada 054: las apps viejas no informan Office; las nuevas informan siempre si inician con el sistema."""
        if self.office:
            return self.office
        if self.sistema == 'android':
            return 'No corresponde'
        return 'No instalado' if self.inicio_automatico is not None else 'Sin informar'

    @property
    def en_linea(self):
        if self.baja or not self.ultima_senal:
            return False
        return self.ultima_senal >= online_cutoff(timezone.now())


class LimiteSolicitudes(models.Model):
    """Contador por ventana de tiempo para limitar la API pública (compartido entre procesos)."""
    clave = models.CharField(max_length=200)
    ventana = models.BigIntegerField()
    cuenta = models.PositiveIntegerField(default=0)

    class Meta:
        constraints = [models.UniqueConstraint(fields=['clave', 'ventana'], name='limite_clave_ventana')]
        indexes = [models.Index(fields=['ventana'])]

class ServerConfig(models.Model):
    interval_seconds = models.PositiveSmallIntegerField('Señal de presencia', default=30,
        choices=[(15, 'Cada 15 segundos'), (20, 'Cada 20 segundos'), (30, 'Cada 30 segundos')])
    downloads_enabled = models.BooleanField('Permitir descargas públicas', default=False)
    support = models.CharField('Contacto de soporte', max_length=120, blank=True)

    # Relay de sesiones (entrada 032): el relay relee esta configuración cada 30 s.
    relay_espera_respuesta = models.PositiveSmallIntegerField(
        'Tiempo para aceptar una solicitud (segundos)', default=60,
        validators=[MinValueValidator(10), MaxValueValidator(300)])
    relay_solicitudes_minuto = models.PositiveSmallIntegerField(
        'Solicitudes por minuto de cada equipo', default=10,
        validators=[MinValueValidator(1), MaxValueValidator(60)])
    relay_acepta_sesiones = models.BooleanField('Aceptar sesiones nuevas', default=True,
        help_text='Apagado, el relay rechaza las solicitudes nuevas. Las sesiones en curso siguen.')
    # Los escribe el relay: cuándo arrancó y su última señal.
    relay_inicio = models.DateTimeField(null=True, blank=True, editable=False)
    relay_senal = models.DateTimeField(null=True, blank=True, editable=False)

    @classmethod
    def interval(cls):
        return cls.objects.filter(pk=1).values_list('interval_seconds', flat=True).first() or settings.KAIROS['INTERVALO_SENAL']


class ReleaseDraft(models.Model):
    version = models.CharField(max_length=32)
    arch = models.CharField(max_length=3)
    digest = models.CharField(max_length=64, unique=True)
    payload = models.BinaryField()
    author = models.CharField(max_length=150)
    created = models.DateTimeField(auto_now_add=True)

    class Meta:
        constraints = [models.UniqueConstraint(fields=['version', 'arch'], name='unique_draft_arch')]


class PanelVisibility(models.Model):
    """Claves habilitadas por el rol. Una lista vacía oculta todas las secciones."""
    group = models.OneToOneField('auth.Group', on_delete=models.CASCADE, related_name='panel_visibility')
    sections = models.JSONField(default=list, blank=True)


class PanelText(models.Model):
    """Textos comunes del panel. Los campos vacíos heredan el catálogo."""
    key = models.CharField(max_length=32, primary_key=True)
    name = models.CharField(max_length=40, blank=True)
    description = models.CharField(max_length=240, blank=True)
