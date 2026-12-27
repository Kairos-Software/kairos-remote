"""Modelos de clientes y equipos.

Un Equipo es una instalación de Kairos Remote. Se crea solo, cuando la app se da de alta
(POST /api/v1/enroll). Su ID público (`codigo`, 9 cifras) es único, no cambia y no se reutiliza:
las bajas son lógicas. En PostgreSQL un trigger (migración 0002) impide cambiar el código o la
identidad y borrar filas, aunque se intente desde fuera de Django.
"""
import uuid

from django.conf import settings
from django.db import models
from django.utils import timezone


class Cliente(models.Model):
    nombre = models.CharField('nombre', max_length=120, unique=True)
    notas = models.TextField('notas', blank=True)
    creado = models.DateTimeField('creado', auto_now_add=True)

    class Meta:
        ordering = ['nombre']
        verbose_name = 'cliente'
        verbose_name_plural = 'clientes'

    def __str__(self):
        return self.nombre


class EquipoQuerySet(models.QuerySet):
    def activos(self):
        return self.filter(baja__isnull=True)

    def en_linea(self):
        limite = timezone.now() - timezone.timedelta(seconds=settings.KAIROS['ONLINE_SEGUNDOS'])
        return self.filter(ultima_senal__gte=limite)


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
    ultima_senal = models.DateTimeField('última señal', null=True, blank=True)
    ultima_ip = models.GenericIPAddressField('última IP', null=True, blank=True)

    # Datos manuales: solo se cambian desde el panel; la señal de la app nunca los pisa.
    alias = models.CharField('alias', max_length=120, blank=True)
    cliente = models.ForeignKey(Cliente, verbose_name='cliente', null=True, blank=True,
                                on_delete=models.PROTECT, related_name='equipos')

    objects = EquipoQuerySet.as_manager()

    class Meta:
        verbose_name = 'equipo'
        verbose_name_plural = 'equipos'
        permissions = [('dar_baja_equipo', 'Puede dar de baja o reactivar equipos')]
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
    def en_linea(self):
        if self.baja or not self.ultima_senal:
            return False
        return timezone.now() - self.ultima_senal <= timezone.timedelta(seconds=settings.KAIROS['ONLINE_SEGUNDOS'])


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
