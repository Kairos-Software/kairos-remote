"""Usuarios, roles y cuenta propia, con pantallas del panel (sin el administrador de Django).

Los permisos se verifican en cada vista del servidor. Reglas de seguridad:
- Nadie puede desactivarse a sí mismo ni quitarse el acceso a Usuarios.
- Solo un superusuario puede ver, crear o editar superusuarios.
- Los roles solo ofrecen los permisos del catálogo PERMISOS (textos en español).
"""
from django import forms
from django.contrib import messages
from django.contrib.auth import password_validation, update_session_auth_hash
from django.contrib.auth.decorators import login_required, permission_required
from django.contrib.auth.forms import PasswordChangeForm
from django.contrib.auth.models import Group, Permission, User
from django.core.exceptions import PermissionDenied
from django.db import transaction
from django.db.models import Count, OuterRef, Q, Subquery, Value
from django.db.models.functions import Coalesce
from django.shortcuts import get_object_or_404, redirect, render
from django.views.decorators.http import require_POST

from dispositivos.models import Equipo, PanelText, PanelVisibility
from proyecto.panel import SECTIONS, default_sections, enabled_sections, section_required, visible_sections

# Catálogo de permisos que se pueden asignar a un rol, agrupados por área.
PERMISOS = [
    ('Equipos', [
        ('dispositivos.view_equipo', 'Ver equipos y su ficha'),
        ('dispositivos.change_equipo', 'Editar ficha y contraseñas'),
        ('dispositivos.ver_contrasenas', 'Ver y copiar contraseñas de equipos'),
        ('dispositivos.delete_equipo', 'Eliminar equipos'),
        ('dispositivos.dar_baja_equipo', 'Dar de baja y reactivar'),
    ]),
    ('Sesiones', [
        ('relay.view_sesion', 'Ver el historial de sesiones'),
        ('relay.gestionar_ids', 'Gestor de IDs: equipos, hardware, usuarios y configuración del relay'),
    ]),
    ('Clientes', [
        ('dispositivos.view_cliente', 'Ver clientes'),
        ('dispositivos.add_cliente', 'Crear clientes'),
        ('dispositivos.change_cliente', 'Editar clientes'),
        ('dispositivos.delete_cliente', 'Eliminar clientes y desvincular sus equipos'),
    ]),
    ('Versiones y servidor', [
        ('dispositivos.add_releasedraft', 'Subir y eliminar borradores de versiones'),
        ('dispositivos.change_serverconfig', 'Cambiar la configuración del servidor'),
    ]),
    ('Usuarios y roles', [
        ('auth.view_user', 'Ver usuarios'),
        ('auth.add_user', 'Crear usuarios'),
        ('auth.change_user', 'Editar usuarios y contraseñas'),
        ('auth.delete_user', 'Eliminar usuarios'),
        ('auth.view_group', 'Ver roles'),
        ('auth.add_group', 'Crear roles'),
        ('auth.change_group', 'Editar roles'),
        ('auth.delete_group', 'Eliminar roles'),
    ]),
]
CODIGOS = [c for _, items in PERMISOS for c, _ in items]
ETIQUETAS = {c: t for _, items in PERMISOS for c, t in items}


def permisos_catalogo():
    """Permission de cada código del catálogo, en el orden de PERMISOS."""
    por_codigo = {}
    condicion = Q()
    for codigo in CODIGOS:
        app, nombre = codigo.split('.')
        condicion |= Q(content_type__app_label=app, codename=nombre)
    for p in Permission.objects.filter(condicion).select_related('content_type'):
        por_codigo[f'{p.content_type.app_label}.{p.codename}'] = p
    return por_codigo


def codigo_de(permiso):
    return f'{permiso.content_type.app_label}.{permiso.codename}'


# ---- Formularios --------------------------------------------------------------------

class DatosForm(forms.ModelForm):
    class Meta:
        model = User
        fields = ['first_name', 'last_name', 'email']
        labels = {'first_name': 'Nombre', 'last_name': 'Apellido', 'email': 'Correo electrónico'}


class UsuarioForm(forms.ModelForm):
    roles = forms.ModelMultipleChoiceField(queryset=Group.objects.order_by('name'), required=False,
                                           widget=forms.CheckboxSelectMultiple, label='Roles')
    clave1 = forms.CharField(label='Contraseña', required=False, strip=False,
                             widget=forms.PasswordInput(attrs={'autocomplete': 'new-password'}))
    clave2 = forms.CharField(label='Repetir contraseña', required=False, strip=False,
                             widget=forms.PasswordInput(attrs={'autocomplete': 'new-password'}))

    class Meta:
        model = User
        fields = ['username', 'first_name', 'last_name', 'email', 'is_active']
        labels = {'username': 'Usuario', 'first_name': 'Nombre', 'last_name': 'Apellido',
                  'email': 'Correo electrónico', 'is_active': 'Puede ingresar al panel'}
        help_texts = {'username': 'Letras, números y @ . + - _ (hasta 150).',
                      'is_active': 'Si se desactiva, la cuenta no puede ingresar pero se conserva.'}

    def __init__(self, *args, editor=None, **kwargs):
        super().__init__(*args, **kwargs)
        self.editor = editor
        self.nuevo = self.instance.pk is None
        if not self.nuevo:
            self.fields['roles'].initial = self.instance.groups.all()
            self.fields['clave1'].label = 'Nueva contraseña (opcional)'
        else:
            self.fields['clave1'].required = True
            self.fields['clave2'].required = True

    def clean(self):
        datos = super().clean()
        c1, c2 = datos.get('clave1'), datos.get('clave2')
        if c1 or c2:
            if c1 != c2:
                self.add_error('clave2', 'Las contraseñas no coinciden.')
            else:
                try:
                    password_validation.validate_password(c1, self.instance)
                except forms.ValidationError as e:
                    self.add_error('clave1', e)
        if self.instance.pk and self.instance.pk == self.editor.pk:
            if datos.get('is_active') is False:
                self.add_error('is_active', 'No podés desactivar tu propia cuenta.')
            if not self.editor.is_superuser:
                roles = datos.get('roles')
                if (not roles or 'usuarios' not in enabled_sections(roles)
                        or not roles.filter(permissions__codename='view_user').exists()
                        or not roles.filter(permissions__codename='change_user').exists()):
                    self.add_error('roles', 'No podés quitarte el acceso a Usuarios.')
        return datos

    def save(self, commit=True):
        usuario = super().save(commit=False)
        if self.cleaned_data.get('clave1'):
            usuario.set_password(self.cleaned_data['clave1'])
        usuario.is_staff = False  # el administrador de Django no se usa
        usuario.save()
        usuario.groups.set(self.cleaned_data['roles'])
        return usuario


class RolForm(forms.ModelForm):
    sections = forms.MultipleChoiceField(choices=[(s.key, s.name) for s in SECTIONS], required=False,
                                        widget=forms.CheckboxSelectMultiple)
    permisos = forms.MultipleChoiceField(choices=[(c, ETIQUETAS[c]) for c in CODIGOS], required=False,
                                         widget=forms.CheckboxSelectMultiple)

    class Meta:
        model = Group
        fields = ['name']
        labels = {'name': 'Nombre del rol'}

    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        initial = default_sections(self.instance.name)
        if self.instance.pk:
            initial = enabled_sections(Group.objects.filter(pk=self.instance.pk))
            self.fields['permisos'].initial = [codigo_de(p) for p in
                                               self.instance.permissions.select_related('content_type')]
        self.fields['sections'].initial = list(initial)

    def clean_sections(self):
        # El marcador distingue apagar todo de enviar un formulario anterior a la entrada 047.
        if 'sections' not in self.data and 'sections_present' not in self.data:
            if not self.instance.pk:
                return default_sections(self.cleaned_data.get('name'))
            return self.fields['sections'].initial
        return self.cleaned_data['sections']

    @transaction.atomic
    def save(self, commit=True):
        rol = super().save()
        catalogo = permisos_catalogo()
        elegidos = [catalogo[c] for c in self.cleaned_data['permisos'] if c in catalogo]
        # Se conservan permisos ajenos al catálogo que el rol ya tuviera.
        ajenos = [p for p in rol.permissions.select_related('content_type') if codigo_de(p) not in ETIQUETAS]
        rol.permissions.set(elegidos + ajenos)
        PanelVisibility.objects.update_or_create(group=rol, defaults={'sections': self.cleaned_data['sections']})
        return rol


class PanelTextForm(forms.Form):
    def __init__(self, texts, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.rows = []
        for section in SECTIONS:
            text = texts.get(section.key) or PanelText(key=section.key)
            name, description = 'name_' + section.key, 'description_' + section.key
            self.fields[name] = forms.CharField(
                label='Nombre del menú', max_length=40, required=False, initial=text.name,
                widget=forms.TextInput(attrs={'placeholder': section.name}))
            self.fields[description] = forms.CharField(
                label='Descripción de la página', max_length=240, required=False, initial=text.description,
                widget=forms.Textarea(attrs={'placeholder': section.description, 'rows': 3}))
            self.rows.append((section, self[name], self[description]))

    @transaction.atomic
    def save(self):
        for section, name, description in self.rows:
            # Solo un campo enviado vacío restablece el valor. Omitirlo conserva el anterior.
            values = {field: self.cleaned_data[bound.name] for field, bound in
                      [('name', name), ('description', description)]
                      if bound.name in self.data and bound.name in self.changed_data}
            if not values:
                continue
            if any(values.values()):
                PanelText.objects.update_or_create(key=section.key, defaults=values)
            else:
                rows = PanelText.objects.filter(key=section.key)
                rows.update(**values)
                rows.filter(name='', description='').delete()


# ---- Vistas -------------------------------------------------------------------------

def _visibles(usuario):
    qs = User.objects.all()
    return qs if usuario.is_superuser else qs.filter(is_superuser=False)


def _con_equipos(usuarios):
    # Una sola cuenta puede figurar en ambos vínculos del mismo equipo. Contarlo una vez.
    equipos = Equipo.objects.filter(Q(cuenta=OuterRef('pk')) | Q(sesion_cuenta=OuterRef('pk')))
    total = equipos.order_by().values(grupo=Value(1)).annotate(n=Count('pk')).values('n')
    return usuarios.annotate(total_equipos=Coalesce(Subquery(total), 0))


@section_required('usuarios')
def usuarios(request):
    lista = _visibles(request.user).prefetch_related('groups').order_by('-is_active', 'username')
    if request.user.has_perm('auth.delete_user'):
        lista = _con_equipos(lista)
    return render(request, 'usuarios/usuarios.html', {
        'seccion': 'usuarios', 'usuarios': lista,
        'activos': lista.filter(is_active=True).count(),
        'total_roles': Group.objects.count(),
        'puede_crear': request.user.has_perm('auth.add_user'),
        'puede_editar': request.user.has_perm('auth.change_user'),
    })


@section_required('usuarios')
def usuario_form(request, pk=None):
    permiso = 'auth.change_user' if pk is not None else 'auth.add_user'
    if not request.user.has_perm(permiso):
        raise PermissionDenied
    instancia = get_object_or_404(_con_equipos(_visibles(request.user)), pk=pk) if pk is not None else User()
    form = UsuarioForm(request.POST or None, instance=instancia, editor=request.user)
    if request.method == 'POST' and form.is_valid():
        usuario = form.save()
        if usuario.pk == request.user.pk and form.cleaned_data.get('clave1'):
            update_session_auth_hash(request, usuario)
        messages.success(request, f'Usuario «{usuario.username}» guardado.')
        return redirect('usuarios')
    return render(request, 'usuarios/usuario_form.html', {
        'seccion': 'usuarios', 'form': form, 'usuario_editado': instancia if pk else None,
    })


@section_required('usuarios')
@permission_required('auth.delete_user', raise_exception=True)
@require_POST
@transaction.atomic
def usuario_eliminar(request, pk):
    # Bloquear en el mismo orden si dos superusuarios intentan eliminarse entre sí.
    activos = []
    if request.user.is_superuser:
        activos = list(User.objects.select_for_update().filter(is_superuser=True, is_active=True)
                       .order_by('pk').values_list('pk', flat=True))
    usuario = get_object_or_404(_visibles(request.user).select_for_update(), pk=pk)
    if request.POST.get('confirmo') != 'si':
        messages.error(request, 'Confirmá la eliminación del usuario para continuar.')
    elif activos == [usuario.pk]:
        messages.error(request, 'No podés eliminar al último superusuario activo.')
    elif usuario.pk == request.user.pk:
        messages.error(request, 'No podés eliminar tu propia cuenta.')
    else:
        usuario.delete()
        messages.success(request, f'Usuario «{usuario.username}» eliminado.')
    return redirect('usuarios')


@section_required('roles')
def roles(request):
    lista = Group.objects.annotate(miembros=Count('user')).prefetch_related('permissions__content_type')
    filas = []
    for rol in lista.order_by('name'):
        codigos = {codigo_de(p) for p in rol.permissions.all()}
        areas = [(area, [(t, c in codigos) for c, t in items]) for area, items in PERMISOS]
        filas.append({'rol': rol, 'areas': areas, 'total': len(codigos & set(CODIGOS))})
    return render(request, 'usuarios/roles.html', {
        'seccion': 'roles', 'filas': filas, 'total_permisos': len(CODIGOS),
        'puede_crear': request.user.has_perm('auth.add_group'),
        'puede_editar': request.user.has_perm('auth.change_group'),
    })


@section_required('roles')
def rol_form(request, pk=None):
    permiso = 'auth.change_group' if pk is not None else 'auth.add_group'
    if not request.user.has_perm(permiso):
        raise PermissionDenied
    instancia = get_object_or_404(Group.objects.annotate(miembros=Count('user')), pk=pk) if pk is not None else Group()
    form = RolForm(request.POST or None, instance=instancia)
    if request.method == 'POST' and form.is_valid():
        rol = form.save()
        messages.success(request, f'Rol «{rol.name}» guardado.')
        # Django conserva los permisos en la instancia que autorizó esta solicitud.
        if (not request.user.is_superuser and request.user.groups.filter(pk=rol.pk).exists()
                and 'roles' not in visible_sections(User.objects.get(pk=request.user.pk))):
            return redirect('mi_cuenta')
        return redirect('roles')
    elegidos = set(form['permisos'].value() or [])
    visible = set(form['sections'].value() or [])
    sections = [(s, s.key in visible, ETIQUETAS.get(s.permission)) for s in request.panel.sections.values()]
    areas = [(area, [(c, t, c in elegidos) for c, t in items]) for area, items in PERMISOS]
    return render(request, 'usuarios/rol_form.html', {
        'seccion': 'roles', 'form': form, 'areas': areas, 'rol': instancia if pk else None, 'sections': sections,
    })


def _pierde_acceso(usuario, rol):
    if usuario.is_superuser or not usuario.groups.filter(pk=rol.pk).exists():
        return False
    restantes = usuario.groups.exclude(pk=rol.pk)
    secciones = enabled_sections(restantes)
    codigos = restantes.filter(permissions__content_type__app_label='auth').values_list(
        'permissions__codename', flat=True)
    permisos = usuario.get_user_permissions() | {'auth.' + codigo for codigo in codigos}
    visibles = visible_sections(usuario)
    for clave, modelo in [('usuarios', 'user'), ('roles', 'group')]:
        if clave in visibles:
            if clave not in secciones or f'auth.view_{modelo}' not in permisos:
                return True
            editar = f'auth.change_{modelo}'
            if usuario.has_perm(editar) and editar not in permisos:
                return True
    return False


@section_required('roles')
@permission_required('auth.delete_group', raise_exception=True)
@require_POST
@transaction.atomic
def rol_eliminar(request, pk):
    editor = get_object_or_404(User.objects.select_for_update(), pk=request.user.pk)
    rol = get_object_or_404(Group.objects.select_for_update(), pk=pk)
    if request.POST.get('confirmo') != 'si':
        messages.error(request, 'Confirmá la eliminación del rol para continuar.')
    elif _pierde_acceso(editor, rol):
        messages.error(request, 'No podés eliminar un rol que te deja sin acceso a Usuarios o a Roles.')
    else:
        rol.delete()
        messages.success(request, f'Rol «{rol.name}» eliminado. Se conservaron las cuentas de sus usuarios.')
    return redirect('roles')


@section_required('roles')
def customize_panel(request):
    if not request.panel.can_customize:
        raise PermissionDenied
    form = PanelTextForm(request.panel.texts, request.POST if request.method == 'POST' else None)
    if request.method == 'POST' and form.is_valid():
        form.save()
        messages.success(request, 'Textos del panel guardados.')
        return redirect('customize_panel')
    return render(request, 'usuarios/personalizar.html', {'seccion': 'roles', 'form': form})


@login_required
def mi_cuenta(request):
    form = PasswordChangeForm(request.user, request.POST or None)
    if request.method == 'POST' and form.is_valid():
        update_session_auth_hash(request, form.save())
        messages.success(request, 'Contraseña actualizada.')
        return redirect('mi_cuenta')
    return _cuenta(request, form, DatosForm(instance=request.user))


@login_required
@require_POST
def editar_datos(request):
    datos = DatosForm(request.POST, instance=request.user)
    if datos.is_valid():
        datos.instance.save(update_fields=datos.Meta.fields)
        messages.success(request, 'Datos personales actualizados.')
        return redirect('mi_cuenta')
    return _cuenta(request, PasswordChangeForm(request.user), datos)


def _cuenta(request, form, datos):
    for campo, texto in (('old_password', 'Contraseña actual'), ('new_password1', 'Nueva contraseña'),
                         ('new_password2', 'Repetir nueva contraseña')):
        form.fields[campo].label = texto
    return render(request, 'usuarios/mi_cuenta.html', {
        'seccion': 'cuenta', 'form': form, 'datos': datos,
        'roles_propios': request.user.groups.order_by('name'),
    })
