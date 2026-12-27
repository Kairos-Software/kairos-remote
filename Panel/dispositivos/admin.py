from django.contrib import admin
from django.utils import timezone

from .models import Cliente, Equipo


@admin.register(Cliente)
class ClienteAdmin(admin.ModelAdmin):
    list_display = ['nombre', 'creado']
    search_fields = ['nombre']


@admin.register(Equipo)
class EquipoAdmin(admin.ModelAdmin):
    list_display = ['codigo', 'nombre_equipo', 'alias', 'cliente', 'sistema', 'arquitectura', 'ultima_senal', 'baja']
    list_filter = ['sistema', 'arquitectura', 'cliente']
    search_fields = ['alias', 'nombre_equipo', 'cliente__nombre']
    readonly_fields = ['codigo', 'alta', 'baja', 'nombre_equipo', 'sistema', 'version_sistema', 'arquitectura',
                       'procesador', 'memoria', 'version_kairos', 'ultima_senal', 'ultima_ip']
    fields = ['codigo', 'alias', 'cliente', 'alta', 'baja', 'nombre_equipo', 'sistema', 'version_sistema',
              'arquitectura', 'procesador', 'memoria', 'version_kairos', 'ultima_senal', 'ultima_ip']
    actions = ['dar_de_baja']

    def has_add_permission(self, request):
        return False  # los equipos se crean solos, cuando la app se da de alta

    def has_delete_permission(self, request, obj=None):
        return False  # las bajas son lógicas: el ID nunca se reutiliza

    @admin.action(description='Dar de baja (el ID queda reservado)', permissions=['dar_baja'])
    def dar_de_baja(self, request, queryset):
        n = queryset.filter(baja__isnull=True).update(baja=timezone.now())
        self.message_user(request, f'{n} equipos dados de baja.')

    def has_dar_baja_permission(self, request):
        return request.user.has_perm('dispositivos.dar_baja_equipo')
