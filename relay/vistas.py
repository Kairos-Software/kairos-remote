"""Pantallas del relay en el panel: Sesiones (historial) y Gestor de IDs."""
from django import forms
from django.conf import settings
from django.contrib import messages
from django.core.paginator import Paginator
from django.db.models import Exists, F, OuterRef, Q
from django.shortcuts import redirect, render
from django.utils import timezone

from dispositivos import alcance
from dispositivos.models import Equipo, ServerConfig
from proyecto.panel import section_required

from .models import Sesion


@section_required('sesiones')
def sesiones(request):
    # Entrada 051: quien no es administrador ve solo las sesiones de los equipos de su cuenta.
    todas = alcance.sesiones(request.user, Sesion.objects.select_related('tecnico', 'receptor'))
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


class ConfigRelayForm(forms.ModelForm):
    class Meta:
        model = ServerConfig
        fields = ['relay_acepta_sesiones', 'relay_espera_respuesta', 'relay_solicitudes_minuto']


@section_required('gestor')
def gestor(request):
    """Gestor de IDs: qué IDs existen, cuáles están conectados al relay o en
    sesión, el hardware y los usuarios de cada equipo, y la configuración del relay."""
    config = ServerConfig.objects.filter(pk=1).first() or ServerConfig(pk=1)
    formulario = ConfigRelayForm(request.POST if request.method == 'POST' else None, instance=config)
    if request.method == 'POST':
        if formulario.is_valid():
            # No sobrescribir la señal del relay ni los ajustes del panel si cambiaron en paralelo.
            ServerConfig.objects.update_or_create(pk=1, defaults=formulario.cleaned_data)
            messages.success(request, 'Configuración del relay guardada. Rige en menos de 30 segundos.')
            return redirect('gestor_ids')
    ahora = timezone.now()
    relay_en_linea = bool(config.relay_senal and ahora - config.relay_senal <= timezone.timedelta(seconds=90))

    abiertas = Sesion.objects.filter(estado__in=['solicitada', 'activa'])
    equipos = alcance.equipos(request.user, Equipo.objects.select_related('cliente')).annotate(
        en_sesion=Exists(abiertas.filter(Q(tecnico=OuterRef('pk')) | Q(receptor=OuterRef('pk')))))
    activos = equipos.filter(baja__isnull=True)
    contadores = {
        'registrados': activos.count(),
        'conectados': activos.filter(relay_conectado__isnull=False).count(),
        'en_sesion': activos.filter(en_sesion=True).count(),
        'baja': equipos.filter(baja__isnull=False).count(),
    }
    lista = equipos
    q = request.GET.get('q', '').strip()[:60]
    if q:
        digitos = ''.join(c for c in q if c.isdigit())
        filtro = (Q(alias__icontains=q) | Q(nombre_equipo__icontains=q) | Q(usuario_actual__icontains=q) |
                  Q(fabricante__icontains=q) | Q(modelo__icontains=q) | Q(procesador__icontains=q))
        if digitos and len(digitos) == len(q.replace(' ', '')):
            filtro |= Q(codigo__startswith=digitos[:9])
        lista = lista.filter(filtro)
    estado = request.GET.get('estado', '')
    if estado == 'en_sesion':
        lista = lista.filter(en_sesion=True, baja__isnull=True)
    elif estado == 'conectado':
        lista = lista.filter(relay_conectado__isnull=False, baja__isnull=True)
    elif estado == 'desconectado':
        lista = lista.filter(relay_conectado__isnull=True, baja__isnull=True)
    elif estado == 'baja':
        lista = lista.filter(baja__isnull=False)
    else:
        estado = ''
    sistema = request.GET.get('sistema', '')
    if sistema in dict(Equipo.SISTEMAS):
        lista = lista.filter(sistema=sistema)
    else:
        sistema = ''
    lista = lista.order_by('-en_sesion', F('relay_conectado').desc(nulls_last=True), 'codigo')
    pagina = Paginator(lista, 50).get_page(request.GET.get('pagina'))

    # Con quién está en sesión cada equipo de la página.
    ids = [e.pk for e in pagina]
    con_quien = {}
    for s in abiertas.filter(Q(tecnico_id__in=ids) | Q(receptor_id__in=ids)).select_related('tecnico', 'receptor'):
        con_quien[s.tecnico_id] = ('asiste a', s.codigo_destino_formateado, s.estado)
        if s.receptor_id:
            con_quien[s.receptor_id] = ('asistido por', s.tecnico.codigo_formateado, s.estado)
    for e in pagina:
        e.sesion_actual = con_quien.get(e.pk)
    parametros = request.GET.copy()
    parametros.pop('pagina', None)
    return render(request, 'relay/gestor.html', {
        'seccion': 'gestor', 'formulario': formulario, 'config': config, 'relay_en_linea': relay_en_linea,
        'contadores': contadores, 'pagina': pagina, 'q': q, 'estado': estado, 'sistema': sistema,
        'parametros': parametros.urlencode(), 'puerto': settings.KAIROS['RELAY_PUERTO'],
    })
