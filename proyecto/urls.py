from django.contrib.auth import views as auth_views
from django.urls import include, path

from api.views import salud

# El administrador de Django no se publica: todo se gestiona con las pantallas del panel.
urlpatterns = [
    path('ingresar/', auth_views.LoginView.as_view(template_name='registration/login.html',
                                                   redirect_authenticated_user=True), name='ingresar'),
    path('salir/', auth_views.LogoutView.as_view(), name='salir'),
    path('salud/', salud, name='salud'),
    path('api/v1/', include('api.urls')),
    path('', include('usuarios.urls')),
    path('', include('relay.urls')),
    path('', include('dispositivos.urls')),
]
