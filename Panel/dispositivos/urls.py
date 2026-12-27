from django.urls import path
from django.views.generic import RedirectView

from . import vistas

urlpatterns = [
    path('', RedirectView.as_view(pattern_name='equipos', permanent=False)),
    path('equipos/', vistas.equipos, name='equipos'),
    path('equipos/<uuid:pk>/', vistas.ficha, name='ficha'),
    path('equipos/<uuid:pk>/baja/', vistas.cambiar_baja, name='cambiar_baja'),
]
