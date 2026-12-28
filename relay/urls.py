from django.urls import path

from . import vistas

urlpatterns = [
    path('sesiones/', vistas.sesiones, name='sesiones'),
    path('gestor-ids/', vistas.gestor, name='gestor_ids'),
]
