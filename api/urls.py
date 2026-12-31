from django.urls import path

from . import views as api

urlpatterns = [
    path('sesiones/nota', api.session_note, name='api_nota_sesion'),
    path('equipo/clave-acceso', api.access_password, name='api_clave_acceso'),
    path('equipos', api.equipos, name='api_equipos'),
    path('equipos/clave', api.equipos, {'password': True}, name='api_equipos_clave'),
    path('equipos/vincular', api.equipos, {'link': True}, name='api_equipos_vincular'),
    path('actualizacion', api.actualizacion, name='api_actualizacion'),
    path('actualizacion/descargar', api.actualizacion, {'descargar': True}, name='api_actualizacion_descargar'),
    path('vincular', api.vincular, name='api_vincular'),
    path('desvincular', api.desvincular, name='api_desvincular'),
    path('enroll', api.enroll, name='api_enroll'),
    path('heartbeat', api.heartbeat, name='api_heartbeat'),
]
