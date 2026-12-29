from django.urls import path
from django.views.generic import RedirectView

from . import vistas

from . import management_views as manage

urlpatterns = [
    path('clientes/acciones/', manage.client_action, name='client_action'),
    path('equipos/acciones/', vistas.equipment_action, name='equipment_action'),
    path('equipos/<uuid:pk>/contrasena/', vistas.reveal, name='reveal'),
    path('clientes/', manage.clients, name='clients'),
    path('clientes/<int:pk>/', manage.clients, name='client_edit'),
    path('clientes/<int:pk>/eliminar/', manage.client_delete, name='client_delete'),
    path('descargas/', manage.downloads, name='downloads'),
    path('descargas/<slug:arch>/', manage.download, name='download'),
    path('versiones/', manage.versions, name='versions'),
    path('versiones/<int:pk>/eliminar/', manage.draft_delete, name='draft_delete'),
    path('configuracion/', manage.server_config, name='server_config'),
    path('', RedirectView.as_view(pattern_name='equipos', permanent=False)),
    path('equipos/', vistas.equipos, name='equipos'),
    path('equipos/<uuid:pk>/', vistas.ficha, name='ficha'),
    path('equipos/<uuid:pk>/eliminar/', vistas.equipment_delete, name='equipment_delete'),
    path('equipos/<uuid:pk>/baja/', vistas.cambiar_baja, name='cambiar_baja'),
]
