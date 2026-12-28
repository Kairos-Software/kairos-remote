"""Pantalla Sesiones del panel: historial de sesiones remotas que registra el relay."""
from django.contrib.auth.decorators import login_required, permission_required
from django.core.paginator import Paginator
from django.db.models import Q
from django.shortcuts import render
from django.utils import timezone

from .models import Sesion


@login_required
@permission_required('relay.view_sesion', raise_exception=True)
def sesiones(request):
    todas = Sesion.objects.select_related('tecnico', 'receptor')
    inicio_dia = timezone.localtime().replace(hour=0, minute=0, second=0, microsecond=0)
    hoy = todas.filter(solicitada__gte=inicio_dia)
    contadores = {
        'activas': todas.filter(estado='activa').count(),
        'hoy': hoy.count(),
        'aceptadas': hoy.filter(aceptada__isnull=False).count(),
        'rechazadas': hoy.filter(estado__in=['rechazada', 'sin_respuesta']).count(),
    }
    lista = todas
    q = ''.join(ch for ch in request.GET.get('q', '') if ch.isdigit())[:9]
    if q:
        lista = lista.filter(Q(codigo_destino__startswith=q) | Q(tecnico__codigo__startswith=q))
    estado = request.GET.get('estado', '')
    if estado in dict(Sesion.ESTADOS):
        lista = lista.filter(estado=estado)
    else:
        estado = ''
    pagina = Paginator(lista, 50).get_page(request.GET.get('pagina'))
    parametros = request.GET.copy()
    parametros.pop('pagina', None)
    return render(request, 'relay/sesiones.html', {
        'seccion': 'sesiones', 'contadores': contadores, 'pagina': pagina, 'q': q, 'estado': estado,
        'estados': Sesion.ESTADOS, 'parametros': parametros.urlencode(),
    })
