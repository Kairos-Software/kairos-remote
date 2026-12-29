from django import forms

from .models import Cliente, Equipo


class FiltroEquiposForm(forms.Form):
    ESTADOS = [('', 'Todos'), ('en_linea', 'En línea'), ('sin_conexion', 'Sin conexión'),
               ('sin_cliente', 'Sin cliente'), ('baja', 'Desactivados')]
    q = forms.CharField(label='Buscar equipo', required=False, max_length=120,
                        widget=forms.TextInput(attrs={'placeholder': 'Cliente, alias, nombre del equipo o ID'}))
    cliente = forms.ModelChoiceField(label='Cliente', queryset=Cliente.objects.all(), required=False,
                                     empty_label='Todos los clientes')
    mis_equipos = forms.BooleanField(label='Mis equipos', required=False)
    estado = forms.ChoiceField(label='Estado', choices=ESTADOS, required=False)


class EquipoForm(forms.ModelForm):
    """Solo datos manuales: el ID y los datos técnicos no se editan desde el panel."""

    clave_usuario = forms.CharField(label='Contraseña de usuario', required=False, max_length=256, strip=False,
                                    widget=forms.PasswordInput(attrs={'autocomplete': 'new-password'}))
    clave_remoto = forms.CharField(label='Contraseña de acceso remoto', required=False, max_length=256, strip=False,
                                   widget=forms.PasswordInput(attrs={'autocomplete': 'new-password'}))

    class Meta:
        model = Equipo
        fields = ['alias', 'cliente', 'tipo', 'marca', 'modelo_manual', 'serie', 'parte']
        widgets = {'alias': forms.TextInput(attrs={'placeholder': 'Ej.: Caja 2 de Farmacia Centro'})}

    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.fields['cliente'].empty_label = 'Sin asignar'
        self.initial['marca'] = self.instance.marca or self.instance.fabricante
        self.initial['modelo_manual'] = self.instance.modelo_manual or self.instance.modelo

    def save(self, commit=True):
        from .secretos import cipher
        obj = super().save(commit=False)
        fields = list(self.Meta.fields)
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

    def clean_pais(self):
        return self.cleaned_data['pais'] or 'Argentina'

    def clean(self):
        data = super().clean()
        if not data.get('apellido') and not data.get('nombre'):
            raise forms.ValidationError('Ingresá al menos el apellido o el nombre del cliente.')
        return data
