from django.urls import path

from . import api

urlpatterns = [
    path('enroll', api.enroll, name='api_enroll'),
    path('heartbeat', api.heartbeat, name='api_heartbeat'),
]
