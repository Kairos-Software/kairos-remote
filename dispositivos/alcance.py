"""Entrada 051: qué ve cada usuario del panel.

Igual que en la app (entradas 045 y 048): un administrador (superusuario o miembro del rol Administrador) ve todos
los equipos, clientes y sesiones. Cualquier otro usuario ve solo los equipos agregados a su cuenta (`Equipo.cuenta`),
los clientes que creó (`Cliente.propietario`) y las sesiones en las que participó alguno de sus equipos. Lo que no
ve no existe para él: las vistas responden 404.
"""
from django.contrib.auth.models import User
from django.db.models import Q

ADMIN_ROLE = 'Administrador'


def es_admin(user):
    if not user.is_authenticated:
        return False
    if not hasattr(user, '_kairos_admin'):
        user._kairos_admin = user.is_superuser or user.groups.filter(name=ADMIN_ROLE).exists()
    return user._kairos_admin


def equipos(user, qs=None):
    from .models import Equipo
    qs = Equipo.objects.all() if qs is None else qs
    return qs if es_admin(user) else qs.filter(cuenta_id=user.pk)


def clientes(user, qs=None):
    from .models import Cliente
    qs = Cliente.objects.all() if qs is None else qs
    return qs if es_admin(user) else qs.filter(propietario_id=user.pk)


def sesiones(user, qs):
    return qs if es_admin(user) else qs.filter(Q(tecnico__cuenta_id=user.pk) | Q(receptor__cuenta_id=user.pk))


def cuentas(user):
    """Cuentas a las que este usuario puede agregar equipos: todas las activas (sin superusuarios para quien no lo
    es) si es administrador; si no, solo la propia."""
    activas = User.objects.filter(is_active=True).order_by('username')
    if not es_admin(user):
        return activas.filter(pk=user.pk)
    return activas if user.is_superuser else activas.filter(is_superuser=False)
