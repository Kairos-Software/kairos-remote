"""Filtros de plantilla del panel."""
from django import template

register = template.Library()


@register.filter
def tamano(valor):
    """Bytes a texto con unidades binarias, como los muestra Windows: 237,5 GB."""
    try:
        n = float(valor)
    except (TypeError, ValueError):
        return '—'
    if n <= 0:
        return '—'
    for unidad in ('B', 'KB', 'MB', 'GB', 'TB'):
        if n < 1024 or unidad == 'TB':
            texto = f'{n:.0f}' if unidad in ('B', 'KB') or n >= 100 else f'{n:.1f}'
            return f'{texto.replace(".", ",")} {unidad}'
        n /= 1024
    return '—'


@register.filter
def porcentaje_usado(particion):
    total = particion.get('total', 0) if isinstance(particion, dict) else 0
    if not total:
        return 0
    return round((total - particion.get('libre', 0)) * 100 / total)
