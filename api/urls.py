from django.urls import path

from . import views as api

urlpatterns = [
    path('vincular', api.vincular, name='api_vincular'),
    path('desvincular', api.desvincular, name='api_desvincular'),
    path('enroll', api.enroll, name='api_enroll'),
    path('heartbeat', api.heartbeat, name='api_heartbeat'),
]
