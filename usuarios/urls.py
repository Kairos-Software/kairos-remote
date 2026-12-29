from django.urls import path

from . import views

urlpatterns = [
    path('usuarios/', views.usuarios, name='usuarios'),
    path('usuarios/nuevo/', views.usuario_form, name='usuario_nuevo'),
    path('usuarios/<int:pk>/', views.usuario_form, name='usuario_editar'),
    path('roles/', views.roles, name='roles'),
    path('roles/personalizar/', views.customize_panel, name='customize_panel'),
    path('roles/nuevo/', views.rol_form, name='rol_nuevo'),
    path('roles/<int:pk>/', views.rol_form, name='rol_editar'),
    path('mi-cuenta/', views.mi_cuenta, name='mi_cuenta'),
]
