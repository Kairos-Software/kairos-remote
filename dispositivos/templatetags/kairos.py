"""Filtros de plantilla del panel."""
from datetime import datetime

from django import template
from django.utils import timezone

register = template.Library()


@register.filter
def online_duration(start):
    """Tiempo continuo en línea, en la mayor unidad completa."""
    if not isinstance(start, datetime) or timezone.is_naive(start):
        return ''
    seconds = max(0, int((timezone.now() - start).total_seconds()))
    for unit, singular, plural in ((365 * 86400, 'año', 'años'), (30 * 86400, 'mes', 'meses'),
                                   (86400, 'día', 'días'), (3600, 'h', 'h'), (60, 'min', 'min'), (1, 's', 's')):
        if seconds >= unit or unit == 1:
            count = seconds // unit
            return f'hace {count} {singular if count == 1 else plural}'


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
