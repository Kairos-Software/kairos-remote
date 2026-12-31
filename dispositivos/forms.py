from django import forms
from django.contrib.auth.models import User

from . import alcance
from .models import Cliente, Equipo


def active_accounts(editor):
    # Entrada 051: quien no es administrador solo puede agregar equipos a su propia cuenta.
    return alcance.cuentas(editor)


class FiltroEquiposForm(forms.Form):
    ESTADOS = [('', 'Todos'), ('en_linea', 'En línea'), ('sin_conexion', 'Sin conexión'),
               ('sin_cliente', 'Sin cliente'), ('baja', 'Desactivados')]
    q = forms.CharField(label='Buscar equipo', required=False, max_length=120,
                        widget=forms.TextInput(attrs={'placeholder': 'Cliente, alias, nombre del equipo o ID'}))
    cliente = forms.ModelChoiceField(label='Cliente', queryset=Cliente.objects.all(), required=False,
                                     empty_label='Todos los clientes')
    mis_equipos = forms.BooleanField(label='Mis equipos', required=False)
    estado = forms.ChoiceField(label='Estado', choices=ESTADOS, required=False)

    def __init__(self, *args, user, **kwargs):
        super().__init__(*args, **kwargs)
        self.fields['cliente'].queryset = alcance.clientes(user)
        if not alcance.es_admin(user):
            del self.fields['mis_equipos']  # ya ve solo los equipos de su cuenta


class EquipoForm(forms.ModelForm):
    """Solo datos manuales: el ID y los datos técnicos no se editan desde el panel."""

    field_order = ['alias', 'cliente', 'cuenta', 'tipo']
    # El modelo mantiene editable=False para impedir cambios implícitos de cuenta.
    cuenta = forms.ChoiceField(label='Cuenta a la que está agregado', required=False,
                               help_text='Cambia en qué cuenta aparece el equipo. La sesión en la app sigue igual.')
    clave_usuario = forms.CharField(label='Contraseña de usuario', required=False, max_length=256, strip=False,
                                    widget=forms.PasswordInput(attrs={'autocomplete': 'new-password'}))
    clave_remoto = forms.CharField(label='Contraseña de acceso remoto', required=False, max_length=256, strip=False,
                                   widget=forms.PasswordInput(attrs={'autocomplete': 'new-password'}))

    class Meta:
        model = Equipo
        fields = ['alias', 'cliente', 'tipo', 'marca', 'modelo_manual', 'serie', 'parte']
        widgets = {'alias': forms.TextInput(attrs={'placeholder': 'Ej.: Caja 2 de Farmacia Centro'})}

    def __init__(self, *args, editor, **kwargs):
        super().__init__(*args, **kwargs)
        choices = [(str(pk), name) for pk, name in active_accounts(editor).values_list('pk', 'username')]
        current = str(self.instance.cuenta_id) if self.instance.cuenta_id else ''
        if current and current not in dict(choices):
            # Una cuenta inactiva o restringida se puede conservar sin ofrecerla para otras altas.
            current = 'conservar'
            choices.insert(0, (current, 'Conservar la cuenta actual'))
        self.fields['cuenta'].choices = [('', 'Sin agregar a ninguna cuenta'), *choices]
        self.initial['cuenta'] = current
        self.fields['cliente'].empty_label = 'Sin asignar'
        self.fields['cliente'].queryset = alcance.clientes(editor)
        self.fields['tipo'].choices = [('', 'Sin especificar'), *[c for c in self.fields['tipo'].choices if c[0]]]
        self.initial['marca'] = self.instance.marca or self.instance.fabricante
        self.initial['modelo_manual'] = self.instance.modelo_manual or self.instance.modelo
        # Entrada 054: serie y parte se proponen con lo que informa el equipo, como marca y modelo.
        self.initial['serie'] = self.instance.serie or self.instance.numero_serie
        self.initial['parte'] = self.instance.parte or self.instance.numero_parte

    def save(self, commit=True):
        from .secretos import cipher
        obj = super().save(commit=False)
        fields = list(self.Meta.fields)
        if 'cuenta' in self.data and 'cuenta' in self.changed_data:
            obj.cuenta_id = int(self.cleaned_data['cuenta']) if self.cleaned_data['cuenta'] else None
            fields.append('cuenta')
        for key in ('usuario', 'remoto'):
            value = self.cleaned_data['clave_' + key]
            if value:
                field = key + '_cifrado'
                setattr(obj, field, cipher().encrypt(value.encode()))
                fields.append(field)
        if commit:
            obj.save(update_fields=fields)
        return obj


class ClientForm(forms.ModelForm):
    class Meta:
        model = Cliente
        fields = ['apellido', 'nombre', 'familia', 'direccion', 'provincia', 'pais', 'celular', 'correo', 'notas']
        widgets = {'notas': forms.Textarea(attrs={'rows': 3}),
                   'celular': forms.TextInput(attrs={'type': 'tel', 'placeholder': '+54 9 …'})}

    def __init__(self, *args, editor, **kwargs):
        super().__init__(*args, **kwargs)
        self.editor = editor
        if alcance.es_admin(editor):
            # Entrada 051: solo un administrador ve y cambia de quién es cada cliente.
            self.fields['propietario'] = forms.ModelChoiceField(
                label='Usuario dueño', required=False, queryset=alcance.cuentas(editor),
                empty_label='Sin dueño (solo administradores)',
                initial=self.instance.propietario_id if self.instance.pk else editor.pk,
                help_text='Solo este usuario (y los administradores) ve al cliente.')

    def save(self, commit=True):
        cliente = super().save(commit=False)
        if 'propietario' in self.fields and 'propietario' in self.data:
            cliente.propietario = self.cleaned_data['propietario']
        elif cliente.pk is None:
            cliente.propietario = self.editor  # quien lo crea queda como dueño
        if commit:
            cliente.save()
        return cliente

    def clean_pais(self):
        return self.cleaned_data['pais'] or 'Argentina'

    def clean(self):
        data = super().clean()
        if not data.get('apellido') and not data.get('nombre'):
            raise forms.ValidationError('Ingresá al menos el apellido o el nombre del cliente.')
        return data
