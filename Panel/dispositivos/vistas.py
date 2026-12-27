"""Vistas del panel web (personal autorizado). Los permisos se verifican en cada vista del
servidor, no solo ocultando botones."""
import re

from django.conf import settings
from django.contrib import messages
from django.contrib.auth.decorators import login_required, permission_required
from django.core.exceptions import PermissionDenied
from django.core.paginator import Paginator
from django.db.models import Q
from django.shortcuts import get_object_or_404, redirect, render
from django.utils import timezone
from django.views.decorators.http import require_POST

from .forms import EquipoForm, FiltroEquiposForm
from .models import Equipo


@login_required
@permission_required('dispositivos.view_equipo', raise_exception=True)
def equipos(request):
    activos = Equipo.objects.activos().select_related('cliente')
    contadores = {
        'registrados': activos.count(),
        'en_linea': activos.en_linea().count(),
        'sin_cliente': activos.filter(cliente__isnull=True).count(),
    }
    filtro = FiltroEquiposForm(request.GET or None)
    lista = activos
    if filtro.is_valid():
        q = filtro.cleaned_data['q'].strip()
        if q:
            condicion = (Q(alias__icontains=q) | Q(nombre_equipo__icontains=q) | Q(cliente__nombre__icontains=q))
            digitos = re.sub(r'[\s.-]', '', q)
            if digitos.isdigit() and len(digitos) <= 9:
                condicion |= Q(codigo=int(digitos)) if len(digitos) == 9 else Q(codigo__startswith=digitos)
            lista = lista.filter(condicion)
        if filtro.cleaned_data['cliente']:
            lista = lista.filter(cliente=filtro.cleaned_data['cliente'])
        estado = filtro.cleaned_data['estado']
        limite = timezone.now() - timezone.timedelta(seconds=settings.KAIROS['ONLINE_SEGUNDOS'])
        if estado == 'en_linea':
            lista = lista.filter(ultima_senal__gte=limite)
        elif estado == 'sin_conexion':
            lista = lista.filter(Q(ultima_senal__lt=limite) | Q(ultima_senal__isnull=True))
        elif estado == 'sin_cliente':
            lista = lista.filter(cliente__isnull=True)
    lista = lista.order_by('-ultima_senal', 'codigo')
    pagina = Paginator(lista, 50).get_page(request.GET.get('pagina'))
    parametros = request.GET.copy()
    parametros.pop('pagina', None)  # para que los enlaces de página conserven los filtros
    return render(request, 'dispositivos/equipos.html', {
        'contadores': contadores, 'filtro': filtro, 'pagina': pagina, 'seccion': 'equipos',
        'parametros': parametros.urlencode(),
    })


@login_required
@permission_required('dispositivos.view_equipo', raise_exception=True)
def ficha(request, pk):
    equipo = get_object_or_404(Equipo.objects.select_related('cliente'), pk=pk)
    puede_editar = request.user.has_perm('dispositivos.change_equipo')
    if request.method == 'POST':
        if not puede_editar:
            raise PermissionDenied
        formulario = EquipoForm(request.POST, instance=equipo)
        if formulario.is_valid():
            formulario.save()
            messages.success(request, 'Datos del equipo guardados.')
            return redirect('ficha', pk=equipo.pk)
    else:
        formulario = EquipoForm(instance=equipo)
    return render(request, 'dispositivos/ficha.html', {
        'equipo': equipo, 'formulario': formulario, 'puede_editar': puede_editar,
        'puede_dar_baja': request.user.has_perm('dispositivos.dar_baja_equipo'), 'seccion': 'equipos',
    })


@login_required
@permission_required('dispositivos.dar_baja_equipo', raise_exception=True)
@require_POST
def cambiar_baja(request, pk):
    equipo = get_object_or_404(Equipo, pk=pk)
    if request.POST.get('confirmo') != 'si':
        messages.error(request, 'Marcá la confirmación para continuar.')
    elif equipo.baja is None:
        equipo.baja = timezone.now()
        equipo.save(update_fields=['baja'])
        messages.success(request, f'Equipo {equipo.codigo_formateado} dado de baja. Su ID queda reservado.')
    else:
        equipo.baja = None
        equipo.save(update_fields=['baja'])
        messages.success(request, f'Equipo {equipo.codigo_formateado} reactivado con el mismo ID.')
    return redirect('ficha', pk=equipo.pk)
