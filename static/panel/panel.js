// Kairos Remote · panel web. Interacciones mínimas, sin bibliotecas externas.
(function () {
  'use strict';

  // Menú lateral en pantallas chicas.
  document.addEventListener('click', function (e) {
    if (e.target.closest('[data-menu]')) document.body.classList.toggle('menu-abierto');
    else if (e.target.closest('[data-cerrar-menu]')) document.body.classList.remove('menu-abierto');
  });
  document.addEventListener('keydown', function (e) {
    if (e.key === 'Escape') document.body.classList.remove('menu-abierto');
  });

  // Avisos: se cierran solos o con la cruz.
  function cerrarAviso(el) {
    el.classList.add('sale');
    setTimeout(function () { el.remove(); }, 320);
  }
  document.querySelectorAll('[data-aviso]').forEach(function (el) {
    setTimeout(function () { cerrarAviso(el); }, 6000);
  });
  document.addEventListener('click', function (e) {
    var b = e.target.closest('[data-cerrar-aviso]');
    if (b) cerrarAviso(b.closest('[data-aviso]'));
  });

  // Copiar un ID u otro texto al portapapeles.
  function copiar(texto) {
    if (navigator.clipboard && window.isSecureContext) return navigator.clipboard.writeText(texto);
    var t = document.createElement('textarea');
    t.value = texto;
    t.setAttribute('readonly', '');
    t.style.position = 'fixed';
    t.style.opacity = '0';
    document.body.appendChild(t);
    t.select();
    try { document.execCommand('copy'); } finally { t.remove(); }
    return Promise.resolve();
  }
  document.addEventListener('click', function (e) {
    var b = e.target.closest('[data-copiar]');
    if (!b) return;
    e.preventDefault();
    copiar(b.getAttribute('data-copiar')).then(function () {
      var previo = b.getAttribute('title');
      b.classList.add('copiado');
      b.setAttribute('title', 'Copiado');
      setTimeout(function () { b.classList.remove('copiado'); b.setAttribute('title', previo || 'Copiar'); }, 1600);
    });
  });

  // Nombre del archivo elegido en la carga de versiones.
  document.addEventListener('change', function (e) {
    var input = e.target;
    if (input.type !== 'file') return;
    var destino = document.querySelector('[data-archivo-nombre]');
    if (destino) destino.textContent = input.files.length ? input.files[0].name : 'Ningún archivo elegido';
  });

  // Actualización en vivo del tablero de equipos (cada 30 s, solo con la pestaña visible).
  var zonas = document.querySelectorAll('[data-vivo]');
  if (zonas.length && window.fetch && window.DOMParser) {
    setInterval(function () {
      if (document.hidden) return;
      var activo = document.activeElement;
      if (activo && /INPUT|SELECT|TEXTAREA/.test(activo.tagName)) return;
      fetch(window.location.href, { credentials: 'same-origin', headers: { 'X-Requested-With': 'fetch' } })
        .then(function (r) { return r.ok ? r.text() : null; })
        .then(function (html) {
          if (!html) return;
          var nuevas = new DOMParser().parseFromString(html, 'text/html').querySelectorAll('[data-vivo]');
          if (nuevas.length !== zonas.length) return;
          zonas.forEach(function (zona, i) { zona.innerHTML = nuevas[i].innerHTML; });
        })
        .catch(function () {});
    }, 30000);
  }
})();
