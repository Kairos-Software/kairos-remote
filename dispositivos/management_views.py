"""Administración del panel. Los ajustes personales nunca pasan por estas vistas."""
from hashlib import sha256
from django.conf import settings
from django.contrib import messages
from django.contrib.auth.decorators import login_required, permission_required
from django.core.exceptions import PermissionDenied
from django.db.models import Count
from django.forms import modelform_factory
from django.http import Http404, HttpResponse
from django.shortcuts import get_object_or_404, redirect, render
from django.views.decorators.http import require_POST, require_safe
from django import forms
from django.db import IntegrityError, transaction
from .models import ReleaseDraft, Cliente, Equipo, ServerConfig

ClientForm = modelform_factory(Cliente, fields=['nombre', 'notas'])
ConfigForm = modelform_factory(ServerConfig, fields=['interval_seconds', 'support', 'downloads_enabled'])
PLATFORMS = {'x86': 'Windows · 32 bits', 'x64': 'Windows · 64 bits'}


@login_required
@permission_required('dispositivos.view_cliente', raise_exception=True)
def clients(request, pk=None):
    instance = get_object_or_404(Cliente, pk=pk) if pk else None
    can_edit = request.user.has_perm('dispositivos.change_cliente' if pk else 'dispositivos.add_cliente')
    if not can_edit and (pk or request.method == 'POST'):
        raise PermissionDenied
    form = ClientForm(request.POST if request.method == 'POST' else None, instance=instance)
    if request.method == 'POST' and form.is_valid():
        form.save()
        messages.success(request, 'Cliente guardado.')
        return redirect('clients')
    return render(request, 'dispositivos/clients.html', dict(seccion='clientes', form=form,
        clients=Cliente.objects.annotate(total=Count('equipos')), editing=pk, can_edit=can_edit))


@login_required
@permission_required('dispositivos.delete_cliente', raise_exception=True)
@require_POST
def client_delete(request, pk):
    client = get_object_or_404(Cliente, pk=pk)
    if client.equipos.exists():
        messages.error(request, f'«{client.nombre}» tiene equipos asignados: reasignalos antes de eliminarlo.')
    else:
        client.delete()
        messages.success(request, f'Cliente «{client.nombre}» eliminado.')
    return redirect('clients')


@login_required
@permission_required('dispositivos.change_serverconfig', raise_exception=True)
def server_config(request):
    obj = ServerConfig.objects.filter(pk=1).first() or ServerConfig(pk=1)
    form = ConfigForm(request.POST if request.method == 'POST' else None, instance=obj)
    if request.method == 'POST' and form.is_valid():
        form.save()
        messages.success(request, 'Configuración guardada. Los equipos reciben el intervalo en la próxima señal.')
        return redirect('server_config')
    return render(request, 'dispositivos/config.html', dict(seccion='configuracion', form=form,
        host=request.build_absolute_uri('/api/v1/'), timeout=settings.KAIROS['ONLINE_SEGUNDOS']))


def package_name(arch):
    """Producción solo sirve los ZIP de Windows armados para producción (scripts/empaquetar_produccion.py),
    que se conectan a kairosremote.grupokairosarg.com. Los de laboratorio (-prueba-) apuntan a la PC de
    desarrollo y nunca se sirven en producción."""
    if arch == 'android':
        return 'KairosRemote-prueba-android.apk'
    return f'KairosRemote-windows-{arch}.zip' if settings.PRODUCCION else f'KairosRemote-prueba-{arch}.zip'


def package(arch):
    if arch not in (*PLATFORMS, 'android'):
        raise Http404
    name = package_name(arch)
    folder = settings.BASE_DIR.parent / 'paquetes' if settings.PRODUCCION else settings.CASA_LOCAL / 'paquetes'
    path = folder / name
    try:
        data = path.read_bytes()
        digest = sha256(data).hexdigest()
        if digest != path.with_suffix('.sha256').read_text().strip():
            raise Http404
    except OSError:
        raise Http404
    return name, data, digest


def package_version(arch):
    """Versión escrita por el script de empaquetado junto al paquete (archivo .version), si está."""
    folder = settings.BASE_DIR.parent / 'paquetes' if settings.PRODUCCION else settings.CASA_LOCAL / 'paquetes'
    try:
        texto = (folder / package_name(arch)).with_suffix('.version').read_text(encoding='ascii').strip()
    except (OSError, UnicodeDecodeError):
        return ''
    return texto if len(texto) <= 32 and all(c.isdigit() or c == '.' for c in texto) else ''


def catalog():
    rows = []
    for arch, title in {**PLATFORMS, 'android': 'Android 7 o posterior'}.items():
        try:
            _, data, digest = package(arch)
            rows.append(dict(arch=arch, title=title, size=len(data), digest=digest, version=package_version(arch),
                             produccion=settings.PRODUCCION))
        except Http404:
            rows.append(dict(arch=arch, title=title))
    return rows


@require_safe
def downloads(request):
    conf = ServerConfig.objects.filter(pk=1).first() or ServerConfig()
    enabled = conf.downloads_enabled or request.user.has_perm('dispositivos.view_equipo')
    return render(request, 'dispositivos/downloads.html', dict(seccion='descargas', packages=catalog(),
                  enabled=enabled, support=conf.support))


@require_safe
def download(request, arch):
    if not (request.user.has_perm('dispositivos.view_equipo') or
            ServerConfig.objects.filter(pk=1, downloads_enabled=True).exists()):
        raise PermissionDenied
    name, data, _ = package(arch)
    response = HttpResponse(data, content_type='application/vnd.android.package-archive' if arch == 'android' else 'application/zip')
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


@login_required
@permission_required('dispositivos.view_equipo', raise_exception=True)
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
    drafts = ReleaseDraft.objects.defer('payload').order_by('-created')[:20] if allowed else []
    versions = Equipo.objects.activos().values('version_kairos', 'arquitectura').annotate(
        total=Count('pk')).order_by('version_kairos', 'arquitectura')
    return render(request, 'dispositivos/versions.html', dict(seccion='versiones', versions=versions, form=form if allowed else None, drafts=drafts))
