"""Vistas del panel web (personal autorizado). Los permisos se verifican en cada vista del
servidor, no solo ocultando botones."""
import logging
import re

from cryptography.fernet import InvalidToken

from django.conf import settings
from django.contrib import messages
from django.contrib.auth.decorators import login_required, permission_required
from django.core.exceptions import PermissionDenied
from django.core.paginator import Paginator
from django.db import connection, transaction
from django.db.models import Count, Q, ProtectedError
from django.http import JsonResponse
from django.views.decorators.cache import never_cache
from django.views.decorators.debug import sensitive_post_parameters, sensitive_variables
from django.shortcuts import get_object_or_404, redirect, render
from django.utils import timezone
from django.views.decorators.http import require_POST

from .forms import EquipoForm, FiltroEquiposForm
from .models import Cliente, Equipo
from .secretos import cipher

audit = logging.getLogger('dispositivos.auditoria')


@login_required
@permission_required('dispositivos.view_equipo', raise_exception=True)
def equipos(request):
    activos = Equipo.objects.activos().select_related('cliente')
    contadores = {
        'registrados': activos.count(),
        'en_linea': activos.en_linea().count(),
        'sin_cliente': activos.filter(cliente__isnull=True).count(),
    }
    filtro, pagina = equipment_page(request)
    parametros = request.GET.copy()
    parametros.pop('pagina', None)  # para que los enlaces de página conserven los filtros
    return render(request, 'dispositivos/equipos.html', {
        'contadores': contadores, 'filtro': filtro, 'pagina': pagina, 'seccion': 'equipos',
        'parametros': parametros.urlencode(), 'graficos': graficos(activos, contadores),
    })


def equipment_page(request):
    filtro = FiltroEquiposForm(request.GET or None)
    # El listado no necesita discos, cuentas del sistema ni secretos de la ficha.
    base = Equipo.objects.select_related('cliente', 'cuenta').only(
        'alias', 'nombre_equipo', 'codigo', 'baja', 'sistema', 'version_sistema', 'arquitectura',
        'ultima_senal', 'cliente__apellido', 'cliente__nombre', 'cliente__numero', 'cuenta__username')
    lista = base.activos()
    if filtro.is_valid():
        if filtro.cleaned_data['estado'] == 'baja':
            lista = base.filter(baja__isnull=False)
        if filtro.cleaned_data['mis_equipos']:
            lista = lista.filter(cuenta=request.user)
        q = filtro.cleaned_data['q'].strip()
        if q:
            condicion = (Q(alias__icontains=q) | Q(nombre_equipo__icontains=q) | Q(cliente__nombre__icontains=q)
                         | Q(cliente__apellido__icontains=q) | Q(cuenta__username__icontains=q))
            digitos = re.sub(r'[\s.-]', '', q)
            if digitos.isdecimal() and len(digitos) <= 9:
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
    elif filtro.is_bound:
        lista = lista.none()
    lista = lista.order_by('-ultima_senal', 'codigo')
    pagina = Paginator(lista, 50).get_page(request.GET.get('pagina'))
    return filtro, pagina


def _barras(filas, total, nombres=None):
    resultado = []
    for clave, cantidad in filas:
        etiqueta = (nombres or {}).get(clave, clave) or 'Sin informar'
        resultado.append({'etiqueta': etiqueta, 'cantidad': cantidad,
                          'porcentaje': round(cantidad * 100 / total) if total else 0})
    return resultado


def graficos(activos, contadores):
    """Datos para los gráficos del tablero (se dibujan con SVG y CSS, sin bibliotecas externas)."""
    total = contadores['registrados']
    en_linea = contadores['en_linea']
    circunferencia = 301.59  # 2 * pi * 48, radio del anillo en el SVG
    sistemas = activos.order_by().values_list('sistema').annotate(n=Count('pk')).order_by('-n')
    versiones = activos.order_by().values_list('version_kairos').annotate(n=Count('pk')).order_by('-n')[:5]
    clientes = (activos.order_by().values_list('cliente__numero', 'cliente__apellido', 'cliente__nombre').annotate(n=Count('pk')).order_by('-n')[:5])
    return {
        'porcentaje_en_linea': round(en_linea * 100 / total) if total else 0,
        'arco': round(circunferencia * en_linea / total, 2) if total else 0,
        'circunferencia': circunferencia,
        'sin_conexion': total - en_linea,
        'sistemas': _barras(sistemas, total, dict(Equipo.SISTEMAS)),
        'versiones': _barras(versiones, total),
        'clientes': _barras([(' '.join(filter(None, (last, first))) or 'Sin asignar', n)
                             for _, last, first, n in clientes], total),
    }


@login_required
@permission_required('dispositivos.view_equipo', raise_exception=True)
@sensitive_post_parameters('clave_usuario', 'clave_remoto')
def ficha(request, pk):
    equipo = get_object_or_404(Equipo.objects.select_related('cliente', 'cuenta'), pk=pk)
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
        'equipo': equipo, 'secretos': [('usuario', 'Contraseña de usuario', bool(equipo.usuario_cifrado)),
                                      ('remoto', 'Contraseña de acceso remoto', bool(equipo.remoto_cifrado))],
        'formulario': formulario, 'puede_editar': puede_editar,
        'puede_dar_baja': request.user.has_perm('dispositivos.dar_baja_equipo'), 'seccion': 'equipos',
        've_usuarios': request.user.has_perm('relay.gestionar_ids'),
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


@login_required
@permission_required(['dispositivos.view_equipo', 'dispositivos.ver_contrasenas'], raise_exception=True)
@require_POST
@never_cache
@sensitive_variables()
def reveal(request, pk):
    key = request.POST.get('tipo')
    if key not in ('usuario', 'remoto'):
        return JsonResponse({'error': 'tipo_invalido'}, status=400)
    obj = get_object_or_404(Equipo, pk=pk)
    token = getattr(obj, key + '_cifrado')
    if not token:
        return JsonResponse({'error': 'sin_contrasena'}, status=404)
    try:
        value = cipher().decrypt(bytes(token)).decode()
    except (InvalidToken, ValueError):
        return JsonResponse({'error': 'no_disponible'}, status=503)
    audit.warning('Consulta de contraseña · usuario=%r pk=%s equipo=%s tipo=%s',
                  request.user.get_username(), request.user.pk, obj.codigo, key)
    return JsonResponse({'clave': value})


def selected_ids(request, page):
    """Rechazar el lote entero si cambió de página o contiene IDs extraños o duplicados."""
    ids = request.POST.getlist('ids')
    visible = {str(item.pk): item.pk for item in page}
    if not ids or len(set(ids)) != len(ids) or not set(ids) <= visible.keys():
        messages.error(request, 'Selección vacía o inválida. Revisá el listado y volvé a seleccionar.')
        return []
    return [visible[value] for value in ids]


@login_required
@permission_required('dispositivos.view_equipo', raise_exception=True)
@require_POST
@transaction.atomic
def equipment_action(request):
    action = request.POST.get('accion')
    permissions = {'asignar': 'change_equipo', 'desactivar': 'dar_baja_equipo',
                   'reactivar': 'dar_baja_equipo', 'eliminar': 'delete_equipo'}
    if action not in permissions or not request.user.has_perm('dispositivos.' + permissions[action]):
        raise PermissionDenied
    back = redirect('equipos')
    if request.GET:
        back['Location'] += '?' + request.GET.urlencode()
    _, page = equipment_page(request)
    ids = selected_ids(request, page)
    if not ids:
        return back
    # Tomar primero el cliente, como en el borrado de clientes que desvincula equipos.
    if action == 'asignar':
        value = request.POST.get('cliente')
        if value == '':
            client = None
        elif value and re.fullmatch('[1-9][0-9]{0,18}', value) and int(value) < 2**63:
            client = Cliente.objects.select_for_update().filter(pk=value).first()
            if not client:
                messages.error(request, 'El cliente ya no existe.')
                return back
        else:
            messages.error(request, 'Elegí un cliente válido o «Sin asignar».')
            return back
    rows = Equipo.objects.filter(pk__in=ids)
    if len(list(rows.order_by('pk').select_for_update().values_list('pk', flat=True))) != len(ids):
        messages.error(request, 'Cambió el listado. Volvé a seleccionar los equipos.')
        return back
    if action == 'asignar':
        count = rows.update(cliente=client)
        result = 'Asignación actualizada'
    elif action == 'desactivar':
        count = rows.activos().update(baja=timezone.now())
        result = 'Equipos desactivados'
    elif action == 'reactivar':
        count = rows.filter(baja__isnull=False).update(baja=None)
        result = 'Equipos reactivados'
    else:
        if request.POST.get('confirmo') != 'si':
            messages.error(request, 'Confirmá la eliminación para continuar.')
            return back
        try:
            with transaction.atomic(), connection.cursor() as cursor:
                cursor.execute("SET LOCAL kairos.eliminar_equipo = 'si'")
                count, _ = rows.delete()
                cursor.execute("SET LOCAL kairos.eliminar_equipo = 'no'")
        except ProtectedError:
            messages.error(request, 'No se eliminó ningún equipo. Hay equipos con historial de sesiones. '
                                    'Podés desactivarlos para conservar ese historial.')
            return back
        result = 'Equipos eliminados'
    messages.success(request, f'{result} · {count}')
    return back
