from django import forms

from .models import Cliente, Equipo


class FiltroEquiposForm(forms.Form):
    ESTADOS = [('', 'Todos'), ('en_linea', 'En línea'), ('sin_conexion', 'Sin conexión'),
               ('sin_cliente', 'Sin cliente')]
    q = forms.CharField(label='Buscar equipo', required=False, max_length=120,
                        widget=forms.TextInput(attrs={'placeholder': 'Cliente, alias, nombre del equipo o ID'}))
    cliente = forms.ModelChoiceField(label='Cliente', queryset=Cliente.objects.all(), required=False,
                                     empty_label='Todos los clientes')
    estado = forms.ChoiceField(label='Estado', choices=ESTADOS, required=False)


class EquipoForm(forms.ModelForm):
    """Solo datos manuales: el ID y los datos técnicos no se editan desde el panel."""

    class Meta:
        model = Equipo
        fields = ['alias', 'cliente']
        widgets = {'alias': forms.TextInput(attrs={'placeholder': 'Ej.: Caja 2 de Farmacia Centro'})}

    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.fields['cliente'].empty_label = 'Sin cliente'
