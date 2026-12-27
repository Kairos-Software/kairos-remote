from django.urls import path
from django.views.generic import RedirectView

from . import vistas

from . import cuentas
from . import management_views as manage

urlpatterns = [
    path('clientes/', manage.clients, name='clients'),
    path('clientes/<int:pk>/', manage.clients, name='client_edit'),
    path('clientes/<int:pk>/eliminar/', manage.client_delete, name='client_delete'),
    path('usuarios/', cuentas.usuarios, name='usuarios'),
    path('usuarios/nuevo/', cuentas.usuario_form, name='usuario_nuevo'),
    path('usuarios/<int:pk>/', cuentas.usuario_form, name='usuario_editar'),
    path('roles/', cuentas.roles, name='roles'),
    path('roles/nuevo/', cuentas.rol_form, name='rol_nuevo'),
    path('roles/<int:pk>/', cuentas.rol_form, name='rol_editar'),
    path('mi-cuenta/', cuentas.mi_cuenta, name='mi_cuenta'),
    path('descargas/', manage.downloads, name='downloads'),
    path('descargas/<slug:arch>/', manage.download, name='download'),
    path('versiones/', manage.versions, name='versions'),
    path('configuracion/', manage.server_config, name='server_config'),
    path('', RedirectView.as_view(pattern_name='equipos', permanent=False)),
    path('equipos/', vistas.equipos, name='equipos'),
    path('equipos/<uuid:pk>/', vistas.ficha, name='ficha'),
    path('equipos/<uuid:pk>/baja/', vistas.cambiar_baja, name='cambiar_baja'),
]
