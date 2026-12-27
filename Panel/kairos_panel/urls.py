from django.contrib import admin
from django.contrib.auth import views as auth_views
from django.urls import include, path

from dispositivos.api import salud

admin.site.site_header = 'Kairos Remote · Administración'
admin.site.site_title = 'Kairos Remote'
admin.site.index_title = 'Clientes, equipos, usuarios y roles'

urlpatterns = [
    path('admin/', admin.site.urls),
    path('ingresar/', auth_views.LoginView.as_view(template_name='registration/login.html',
                                                   redirect_authenticated_user=True), name='ingresar'),
    path('salir/', auth_views.LogoutView.as_view(), name='salir'),
    path('salud/', salud, name='salud'),
    path('api/v1/', include('dispositivos.api_urls')),
    path('', include('dispositivos.urls')),
]
