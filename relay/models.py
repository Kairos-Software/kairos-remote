"""Historial de sesiones remotas (requisito: quién, a qué equipo, cuándo, permisos, aceptación o
rechazo y fin). Lo escribe el relay (servidor.py); el panel solo lo muestra."""
from django.db import models

from dispositivos.models import Equipo


class Sesion(models.Model):
    ESTADOS = [
        ('solicitada', 'Esperando respuesta'),
        ('activa', 'En curso'),
        ('finalizada', 'Finalizada'),
        ('cortada', 'Cortada'),
        ('rechazada', 'Rechazada'),
        ('sin_respuesta', 'Sin respuesta'),
        ('ocupado', 'Equipo ocupado'),
        ('no_disponible', 'Equipo no conectado'),
        ('cancelada', 'Cancelada por el técnico'),
    ]
    LADOS = [('tecnico', 'Técnico'), ('receptor', 'Equipo asistido'), ('servidor', 'Servidor')]

    # Mismo valor que los 16 bytes aleatorios que eligió la app del técnico: un reintento con el
    # mismo identificador no puede duplicar la sesión.
    id = models.UUIDField(primary_key=True, editable=False)
    tecnico = models.ForeignKey(Equipo, verbose_name='técnico', on_delete=models.PROTECT,
                                related_name='sesiones_dadas')
    receptor = models.ForeignKey(Equipo, verbose_name='equipo asistido', on_delete=models.PROTECT,
                                 related_name='sesiones_recibidas', null=True, blank=True)
    # ID pedido por el técnico, aunque no exista ningún equipo con ese ID.
    codigo_destino = models.PositiveIntegerField('ID pedido')
    permisos_pedidos = models.PositiveSmallIntegerField('permisos pedidos')
    permisos_concedidos = models.PositiveSmallIntegerField('permisos concedidos', default=0)
    estado = models.CharField('estado', max_length=16, choices=ESTADOS)
    solicitada = models.DateTimeField('solicitada')
    aceptada = models.DateTimeField('aceptada', null=True, blank=True)
    finalizada = models.DateTimeField('finalizada', null=True, blank=True)
    nota = models.TextField(blank=True)
    # Entrada 058: el técnico pidió la sesión con la prueba de la contraseña de acceso. Si el equipo la aceptó, la
    # contraseña era correcta y la app técnica puede guardarla en el panel aunque el equipo no sea de su cuenta.
    con_contrasena = models.BooleanField('pedida con contraseña', default=False)
    # Entrada 055: ajustes que el técnico cambió desde la sesión, [{"hora", "ajustes": [nombres]}], sin valores.
    ajustes_remotos = models.JSONField('ajustes cambiados desde la sesión', default=list, blank=True)
    fin_por = models.CharField('terminó', max_length=8, choices=LADOS, blank=True)
    ip_tecnico = models.GenericIPAddressField('IP del técnico', null=True, blank=True)
    ip_receptor = models.GenericIPAddressField('IP del equipo asistido', null=True, blank=True)

    class Meta:
        verbose_name = 'sesión'
        verbose_name_plural = 'sesiones'
        ordering = ['-solicitada']
        permissions = [('gestionar_ids', 'Puede usar el Gestor de IDs y configurar el relay')]
        indexes = [models.Index(fields=['-solicitada']), models.Index(fields=['estado'])]

    def __str__(self):
        return f'{self.tecnico.codigo_formateado} → {self.codigo_destino} ({self.get_estado_display()})'

    @property
    def codigo_destino_formateado(self):
        c = str(self.codigo_destino)
        return f'{c[0:3]} {c[3:6]} {c[6:9]}'

    @property
    def duracion(self):
        if self.aceptada and self.finalizada:
            return self.finalizada - self.aceptada
        return None

    @property
    def duracion_texto(self):
        """'45 s', '12 min' o '1 h 05 min'. Vacío si la sesión no llegó a aceptarse."""
        if not self.aceptada:
            return ''
        from django.utils import timezone
        segundos = int(((self.finalizada or timezone.now()) - self.aceptada).total_seconds())
        if segundos < 60:
            return f'{max(segundos, 0)} s'
        minutos = segundos // 60
        if minutos < 60:
            return f'{minutos} min'
        return f'{minutos // 60} h {minutos % 60:02d} min'

    @property
    def permisos_texto(self):
        nombres = []
        valor = self.permisos_concedidos or self.permisos_pedidos
        for bit, nombre in ((1, 'Ver'), (2, 'Controlar'), (4, 'Portapapeles'), (8, 'Archivos'), (16, 'Audio')):
            if valor & bit:
                nombres.append(nombre)
        return ', '.join(nombres) or '—'
