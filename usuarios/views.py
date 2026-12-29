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
from django.db.models import Count, Q
from django.shortcuts import get_object_or_404, redirect, render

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
        ('dispositivos.add_releasedraft', 'Subir versiones para revisión'),
        ('dispositivos.change_serverconfig', 'Cambiar la configuración del servidor'),
    ]),
    ('Usuarios y roles', [
        ('auth.view_user', 'Ver usuarios'),
        ('auth.add_user', 'Crear usuarios'),
        ('auth.change_user', 'Editar usuarios y contraseñas'),
        ('auth.view_group', 'Ver roles'),
        ('auth.add_group', 'Crear roles'),
        ('auth.change_group', 'Editar roles'),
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
                roles = datos.get('roles') or []
                if not any(r.permissions.filter(codename='change_user').exists() for r in roles):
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
    permisos = forms.MultipleChoiceField(choices=[(c, ETIQUETAS[c]) for c in CODIGOS], required=False,
                                         widget=forms.CheckboxSelectMultiple)

    class Meta:
        model = Group
        fields = ['name']
        labels = {'name': 'Nombre del rol'}

    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        if self.instance.pk:
            self.fields['permisos'].initial = [codigo_de(p) for p in
                                               self.instance.permissions.select_related('content_type')]

    def save(self, commit=True):
        rol = super().save()
        catalogo = permisos_catalogo()
        elegidos = [catalogo[c] for c in self.cleaned_data['permisos'] if c in catalogo]
        # Se conservan permisos ajenos al catálogo que el rol ya tuviera.
        ajenos = [p for p in rol.permissions.select_related('content_type') if codigo_de(p) not in ETIQUETAS]
        rol.permissions.set(elegidos + ajenos)
        return rol


# ---- Vistas -------------------------------------------------------------------------

def _visibles(usuario):
    qs = User.objects.all()
    return qs if usuario.is_superuser else qs.filter(is_superuser=False)


@login_required
@permission_required('auth.view_user', raise_exception=True)
def usuarios(request):
    lista = _visibles(request.user).prefetch_related('groups').order_by('-is_active', 'username')
    return render(request, 'usuarios/usuarios.html', {
        'seccion': 'usuarios', 'usuarios': lista,
        'activos': lista.filter(is_active=True).count(),
        'total_roles': Group.objects.count(),
        'puede_crear': request.user.has_perm('auth.add_user'),
        'puede_editar': request.user.has_perm('auth.change_user'),
    })


@login_required
def usuario_form(request, pk=None):
    permiso = 'auth.change_user' if pk else 'auth.add_user'
    if not request.user.has_perm(permiso):
        raise PermissionDenied
    instancia = get_object_or_404(_visibles(request.user), pk=pk) if pk else User()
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


@login_required
@permission_required('auth.view_group', raise_exception=True)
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


@login_required
def rol_form(request, pk=None):
    permiso = 'auth.change_group' if pk else 'auth.add_group'
    if not request.user.has_perm(permiso):
        raise PermissionDenied
    instancia = get_object_or_404(Group, pk=pk) if pk else Group()
    form = RolForm(request.POST or None, instance=instancia)
    if request.method == 'POST' and form.is_valid():
        rol = form.save()
        messages.success(request, f'Rol «{rol.name}» guardado.')
        return redirect('roles')
    elegidos = set(form['permisos'].value() or [])
    areas = [(area, [(c, t, c in elegidos) for c, t in items]) for area, items in PERMISOS]
    return render(request, 'usuarios/rol_form.html', {
        'seccion': 'roles', 'form': form, 'areas': areas, 'rol': instancia if pk else None,
    })


@login_required
def mi_cuenta(request):
    form = PasswordChangeForm(request.user, request.POST or None)
    for campo, texto in (('old_password', 'Contraseña actual'), ('new_password1', 'Nueva contraseña'),
                         ('new_password2', 'Repetir nueva contraseña')):
        form.fields[campo].label = texto
    if request.method == 'POST' and form.is_valid():
        update_session_auth_hash(request, form.save())
        messages.success(request, 'Contraseña actualizada.')
        return redirect('mi_cuenta')
    return render(request, 'usuarios/mi_cuenta.html', {
        'seccion': 'cuenta', 'form': form,
        'roles_propios': request.user.groups.order_by('name'),
    })
