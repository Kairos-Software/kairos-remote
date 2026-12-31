"""Administración del panel. Los ajustes personales nunca pasan por estas vistas."""
from datetime import datetime, timezone as dt_timezone
from hashlib import sha256

from django import forms
from django.conf import settings
from django.contrib import messages
from django.contrib.auth.decorators import permission_required
from django.core.exceptions import PermissionDenied
from django.core.paginator import Paginator
from django.db import IntegrityError, transaction
from django.db.models import Count, Q
from django.forms import modelform_factory
from django.http import Http404, HttpResponse
from django.shortcuts import get_object_or_404, redirect, render
from django.views.decorators.http import require_POST, require_safe

from proyecto.panel import section_required

from . import alcance
from .forms import ClientForm
from .models import ReleaseDraft, Cliente, Equipo, ServerConfig
from .vistas import selected_ids

ConfigForm = modelform_factory(ServerConfig, fields=['interval_seconds', 'support', 'downloads_enabled'])
PLATFORMS = {'x86': 'Windows · 32 bits', 'x64': 'Windows · 64 bits'}
# Android (entrada 040): la app y, aparte, el complemento con el servicio de accesibilidad, que
# Play Protect bloquea en apps instaladas fuera de Play. Así la app principal se instala sin bloqueo.
ANDROID = {'android': 'Android 7 o posterior', 'android-control': 'Control de Android · complemento'}
ANDROID_FILES = {'android': 'KairosRemote-android.apk', 'android-control': 'KairosRemote-control-android.apk'}


@section_required('clientes')
def clients(request, pk=None):
    instance = get_object_or_404(alcance.clientes(request.user), pk=pk) if pk is not None else None
    can_edit = request.user.has_perm('dispositivos.change_cliente' if instance else 'dispositivos.add_cliente')
    if not can_edit and (instance or request.method == 'POST'):
        raise PermissionDenied
    form = ClientForm(request.POST if request.method == 'POST' else None, instance=instance, editor=request.user)
    if request.method == 'POST' and form.is_valid():
        form.save()
        messages.success(request, 'Cliente guardado.')
        return redirect('clients')
    page = client_page(request)
    return render(request, 'dispositivos/clients.html', dict(seccion='clientes', form=form,
        clients=page, editing=pk, can_edit=can_edit, ver_duenos=alcance.es_admin(request.user)))


def client_page(request):
    # Entrada 051: cada usuario ve sus clientes y, de cada uno, solo los equipos de su cuenta.
    equipos = Q() if alcance.es_admin(request.user) else Q(equipos__cuenta_id=request.user.pk)
    matches = alcance.clientes(request.user).select_related('propietario').annotate(total=Count('equipos', filter=equipos))
    query = request.GET.get('q', '').strip()
    if query:
        matches = matches.filter(Q(apellido__icontains=query) | Q(nombre__icontains=query)
                                 | Q(numero__startswith=query) | Q(familia__icontains=query)
                                 | Q(celular__icontains=query) | Q(correo__icontains=query))
    return Paginator(matches.order_by('apellido', 'nombre', 'numero'), 50).get_page(request.GET.get('pagina'))


@section_required('clientes')
@permission_required('dispositivos.delete_cliente', raise_exception=True)
@require_POST
@transaction.atomic
def client_action(request):
    if request.POST.get('accion') != 'eliminar' or request.POST.get('confirmo') != 'si':
        messages.error(request, 'Confirmá la eliminación de clientes para continuar.')
    else:
        ids = selected_ids(request, client_page(request))
        if ids:
            clients = alcance.clientes(request.user).filter(pk__in=ids)
            if len(list(clients.order_by('pk').select_for_update())) == len(ids):
                clients.delete()
                messages.success(request, f'Clientes eliminados · {len(ids)}. Sus equipos quedaron sin asignar.')
            else:
                messages.error(request, 'Cambió el listado. Volvé a seleccionar los clientes.')
    return redirect('clients')


@section_required('clientes')
@permission_required('dispositivos.delete_cliente', raise_exception=True)
@require_POST
def client_delete(request, pk):
    client = get_object_or_404(alcance.clientes(request.user), pk=pk)
    if request.POST.get('confirmo') != 'si':
        messages.error(request, f'Confirmá la eliminación de «{client}» para continuar.')
    else:
        client.delete()
        messages.success(request, f'Cliente «{client}» eliminado.')
    return redirect('clients')


@section_required('configuracion')
def server_config(request):
    obj = ServerConfig.objects.filter(pk=1).first() or ServerConfig(pk=1)
    form = ConfigForm(request.POST if request.method == 'POST' else None, instance=obj)
    if request.method == 'POST' and form.is_valid():
        # El Gestor y la señal del relay escriben otros campos de la misma fila.
        ServerConfig.objects.update_or_create(pk=1, defaults=form.cleaned_data)
        messages.success(request, 'Configuración guardada. Los equipos reciben el intervalo en la próxima señal.')
        return redirect('server_config')
    return render(request, 'dispositivos/config.html', dict(seccion='configuracion', form=form,
        host=request.build_absolute_uri('/api/v1/'), timeout=settings.KAIROS['ONLINE_SEGUNDOS']))


def package_folder():
    return settings.BASE_DIR.parent / 'paquetes' if settings.PRODUCCION else settings.CASA_LOCAL / 'paquetes'


def package_name(arch):
    """Si hay un portable, se verifica ese EXE. Nunca recurrir al ZIP si falla su hash."""
    if arch in ANDROID_FILES:
        return ANDROID_FILES[arch]
    portable = f'KairosRemote-windows-{arch}.exe'
    if (package_folder() / portable).is_file():
        return portable
    return f'KairosRemote-windows-{arch}.zip' if settings.PRODUCCION else f'KairosRemote-prueba-{arch}.zip'


def package(arch):
    if arch not in (*PLATFORMS, *ANDROID):
        raise Http404
    name = package_name(arch)
    folder = package_folder()
    path = folder / name
    try:
        data = path.read_bytes()
        digest = sha256(data).hexdigest()
        if digest != path.with_suffix('.sha256').read_text(encoding='ascii').strip():
            raise Http404
    except (OSError, UnicodeDecodeError):
        raise Http404
    return name, data, digest


def package_version(name):
    """Versión escrita por el script de empaquetado junto al paquete (archivo .version), si está."""
    folder = package_folder()
    try:
        texto = (folder / name).with_suffix('.version').read_text(encoding='ascii').strip()
    except (OSError, UnicodeDecodeError):
        return ''
    return texto if len(texto) <= 32 and all(c.isdigit() or c == '.' for c in texto) else ''


def package_date(name):
    """Entrada 054: cuándo se publicó el paquete (fecha del archivo en la carpeta de paquetes)."""
    try:
        return datetime.fromtimestamp((package_folder() / name).stat().st_mtime, tz=dt_timezone.utc)
    except (OSError, OverflowError, ValueError):
        return None


def catalog():
    rows = []
    for arch, title in {**PLATFORMS, **ANDROID}.items():
        try:
            name, data, digest = package(arch)
            rows.append(dict(arch=arch, title=title, size=len(data), digest=digest, version=package_version(name),
                             format=name.rsplit('.', 1)[1].upper(), updated=package_date(name),
                             produccion=settings.PRODUCCION))
        except Http404:
            rows.append(dict(arch=arch, title=title))
    return rows


@section_required('descargas')
@require_safe
def downloads(request):
    conf = ServerConfig.objects.filter(pk=1).first() or ServerConfig()
    enabled = conf.downloads_enabled or request.user.has_perm('dispositivos.view_equipo')
    return render(request, 'dispositivos/downloads.html', dict(seccion='descargas', packages=catalog(),
                  enabled=enabled, support=conf.support))


@section_required('descargas')
@require_safe
def download(request, arch):
    if not (request.user.has_perm('dispositivos.view_equipo') or
            ServerConfig.objects.filter(pk=1, downloads_enabled=True).exists()):
        raise PermissionDenied
    name, data, _ = package(arch)
    mime = {'apk': 'application/vnd.android.package-archive', 'zip': 'application/zip',
            'exe': 'application/octet-stream'}
    response = HttpResponse(data, content_type=mime[name.rsplit('.', 1)[1]])
    response['Content-Disposition'] = f'attachment; filename="{name}"'
    response['Cache-Control'] = 'private, no-store'
    return response


class DraftForm(forms.Form):
    version = forms.RegexField(r'\A(?:0|[1-9][0-9]{0,6})(?:\.(?:0|[1-9][0-9]{0,6})){2}\Z',
                               label='Versión (ej. 1.2.3)')
    arch = forms.ChoiceField(choices=[*PLATFORMS.items(), ('apk', 'Android')], label='Arquitectura')
    package = forms.FileField(label='ZIP de Windows o APK (hasta 32 MiB)')

    def clean_package(self):
        file = self.cleaned_data['package']
        android = self.cleaned_data.get('arch') == 'apk'
        if file.size > 32 * 1024 * 1024 or not file.name.lower().endswith('.apk' if android else '.zip'):
            raise forms.ValidationError('Revisá la extensión y el límite de 32 MiB.')
        from zipfile import BadZipFile, ZipFile
        try:
            with ZipFile(file) as archive:
                names = archive.namelist()
                if android:
                    if names.count('AndroidManifest.xml') != 1 or names.count('classes.dex') != 1:
                        raise forms.ValidationError('APK incompleto.')
                elif names.count('bin/KairosRemote.exe') != 1 or names.count('bin/kairos_core.dll') != 1:
                    raise forms.ValidationError('Faltan los binarios de Kairos Remote o están duplicados.')
        except (BadZipFile, ValueError, OSError):
            raise forms.ValidationError('El ZIP no es válido.')
        file.seek(0)
        return file.read()


@section_required('versiones')
def versions(request):
    allowed = request.user.is_superuser or request.user.has_perm('dispositivos.add_releasedraft')
    form = DraftForm(request.POST, request.FILES) if request.method == 'POST' else DraftForm()
    if request.method == 'POST':
        if not allowed:
            raise PermissionDenied
        if form.is_valid():
            data = form.cleaned_data
            payload = data['package']
            try:
                with transaction.atomic():
                    ReleaseDraft.objects.create(version=data['version'], arch=data['arch'],
                        digest=sha256(payload).hexdigest(), payload=payload, author=request.user.get_username())
            except IntegrityError:
                form.add_error(None, 'Ese archivo o versión para esta arquitectura ya existe.')
            else:
                messages.success(request, 'Borrador guardado. La distribución sigue desactivada.')
                return redirect('versions')
    drafts = []
    if allowed:
        rows = ReleaseDraft.objects.defer('payload').order_by('-created', '-pk')
        drafts = Paginator(rows, 20).get_page(request.GET.get('pagina'))
    versions = alcance.equipos(request.user, Equipo.objects.activos()).values('version_kairos', 'arquitectura').annotate(
        total=Count('pk')).order_by('version_kairos', 'arquitectura')
    return render(request, 'dispositivos/versions.html', dict(seccion='versiones', versions=versions, form=form if allowed else None, drafts=drafts))


@section_required('versiones')
@permission_required('dispositivos.add_releasedraft', raise_exception=True)
@require_POST
def draft_delete(request, pk):
    draft = get_object_or_404(ReleaseDraft.objects.defer('payload'), pk=pk)
    if request.POST.get('confirmo') != 'si':
        messages.error(request, 'Confirmá la eliminación del borrador para continuar.')
    else:
        draft.delete()
        messages.success(request, f'Borrador {draft.version} ({draft.arch}) eliminado.')
    return redirect('versions')
