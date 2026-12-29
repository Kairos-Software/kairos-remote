// Kairos Remote · panel web. Interacciones mínimas, sin bibliotecas externas.
(function () {
  'use strict';

  // Restablecer solo prepara los campos. Guardar confirma todos los cambios juntos.
  document.querySelectorAll('[data-restablecer]').forEach(function (button) {
    button.addEventListener('click', function () {
      var section = button.closest('section');
      section.querySelector('input[type=text]').value = '';
      section.querySelector('textarea').value = '';
      section.querySelector('input[type=text]').focus();
    });
  });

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
  async function copiar(texto) {
    // Algunos navegadores (o ventanas integradas) rechazan la API moderna: se prueba la clásica.
    if (navigator.clipboard && window.isSecureContext) {
      try { return await navigator.clipboard.writeText(texto); } catch (e) { /* sigue abajo */ }
    }
    var t = document.createElement('textarea');
    t.value = texto;
    t.setAttribute('readonly', '');
    t.style.position = 'fixed';
    t.style.opacity = '0';
    document.body.appendChild(t);
    try {
      t.select();
      if (!document.execCommand('copy')) throw new Error('No se pudo copiar');
    } finally {
      t.remove();
    }
  }
  const copyNotice = document.querySelector('.aviso-copia');
  let copyTimer, copyButton, copyRequest = 0;
  function clearCopyNotice() {
    clearTimeout(copyTimer);
    copyNotice.textContent = '';
    if (copyButton) {
      copyButton.classList.remove('copiado');
      copyButton.querySelector('use').setAttribute('href', '#i-copiar');
      copyButton = null;
    }
  }
  document.addEventListener('click', async event => {
    const button = event.target.closest('[data-copiar]');
    if (!button) return;
    event.preventDefault();
    const request = ++copyRequest;
    const text = button.dataset.copiar;
    clearCopyNotice();
    try {
      await copiar(text);
      if (request !== copyRequest) return;
      copyButton = button;
      button.classList.add('copiado');
      button.querySelector('use').setAttribute('href', '#i-check');
      copyNotice.classList.remove('error');
      copyNotice.textContent = /^\d{9}$/.test(text) ? 'ID ' + text.match(/.{3}/g).join(' ') + ' copiado' : 'Copiado';
    } catch {
      if (request !== copyRequest) return;
      copyNotice.classList.add('error');
      copyNotice.textContent = 'No se pudo copiar';
    }
    copyTimer = setTimeout(clearCopyNotice, 2000);
  });

  // Nombre del archivo elegido en la carga de versiones.
  document.addEventListener('change', function (e) {
    var input = e.target;
    if (input.type !== 'file') return;
    var destino = document.querySelector('[data-archivo-nombre]');
    if (destino) destino.textContent = input.files.length ? input.files[0].name : 'Ningún archivo elegido';
  });

  // La lista se reemplaza al actualizar. Delegamos los eventos en el documento.
  function updateSelection(form) {
    const all = form.querySelector('[data-todos]');
    if (!all) return;
    const count = form.querySelectorAll('[name=ids]:checked').length;
    all.checked = count > 0 && count === form.querySelectorAll('[name=ids]').length;
    all.indeterminate = count > 0 && !all.checked;
    form.querySelector('[data-barra]').hidden = !count;
    form.querySelectorAll('[data-cantidad]').forEach(el => {
      el.textContent = count + (count === 1 ? ' seleccionado' : ' seleccionados');
    });
  }
  window.addEventListener('pageshow', () => document.querySelectorAll('[data-lote]').forEach(updateSelection));
  document.addEventListener('change', event => {
    const form = event.target.closest('[data-lote]');
    if (!form) return;
    if (event.target.matches('[data-todos]')) {
      form.querySelectorAll('[name=ids]').forEach(box => { box.checked = event.target.checked; });
    }
    updateSelection(form);
  });
  // Ventanas de confirmación: un botón con data-abrir="id" abre el <dialog> con ese id.
  document.addEventListener('click', event => {
    const opener = event.target.closest('[data-abrir]');
    if (opener) {
      const dialog = document.getElementById(opener.dataset.abrir);
      if (dialog && dialog.showModal) dialog.showModal();
    }
    // Un clic en el fondo oscuro (fuera del contenido) cierra la ventana.
    if (event.target.matches('dialog[open]')) {
      const box = event.target.getBoundingClientRect();
      if (event.clientX < box.left || event.clientX > box.right || event.clientY < box.top || event.clientY > box.bottom) {
        event.target.close();
      }
    }
  });
  document.addEventListener('click', event => {
    const open = event.target.closest('[data-eliminar]');
    if (open) open.form.querySelector('dialog').showModal();
    const cancel = event.target.closest('[data-cancelar]');
    if (cancel) cancel.closest('dialog').close();
  });
  document.addEventListener('submit', event => {
    const form = event.target;
    if (!form.matches('[data-lote]')) return;
    const confirm = form.querySelector('[name=confirmo]');
    if (confirm) confirm.disabled = !(event.submitter && event.submitter.value === 'eliminar'
                                     && form.querySelector('dialog').open);
  });

  // Solo se pide el secreto elegido. Limpiar también al abandonar la página o cambiar de pestaña.
  document.querySelectorAll('[data-secreto]').forEach(form => {
    const eye = form.querySelector('[data-ver]');
    if (!eye) return;
    const copy = form.querySelector('[data-copia-clave]');
    const output = form.querySelector('output');
    const status = form.querySelector('small');
    let timer, pending;
    function hide() {
      clearTimeout(timer);
      if (pending) pending.abort();
      output.textContent = '••••••••';
      eye.setAttribute('aria-pressed', 'false');
      copy.disabled = true;
      status.textContent = '';
    }
    window.addEventListener('pagehide', hide);
    document.addEventListener('visibilitychange', () => { if (document.hidden) hide(); });
    eye.addEventListener('click', async () => {
      if (!copy.disabled) return hide();
      eye.disabled = true;
      pending = new AbortController();
      try {
        const response = await fetch(form.action, { method: 'POST', body: new FormData(form),
          credentials: 'same-origin', mode: 'same-origin', cache: 'no-store', signal: pending.signal });
        if (!response.ok) throw new Error();
        const data = await response.json();
        if (pending.signal.aborted || document.hidden) return;
        output.textContent = data.clave;
        eye.setAttribute('aria-pressed', 'true');
        copy.disabled = false;
        timer = setTimeout(hide, 30000);
      } catch (error) {
        if (error.name !== 'AbortError') status.textContent = 'No se pudo mostrar la contraseña.';
      } finally {
        pending = null;
        eye.disabled = false;
      }
    });
    copy.addEventListener('click', async () => {
      try {
        await navigator.clipboard.writeText(output.textContent);
        status.textContent = 'Copiada';
      } catch {
        status.textContent = 'Seleccioná el texto para copiarlo.';
      }
    });
  });

  // Actualización en vivo del tablero de equipos (cada 30 s, solo con la pestaña visible).
  var zonas = document.querySelectorAll('[data-vivo]');
  if (zonas.length && window.fetch && window.DOMParser) {
    setInterval(function () {
      if (document.hidden || document.querySelector('[data-lote] [name=ids]:checked')) return;
      var activo = document.activeElement;
      if (activo && /INPUT|SELECT|TEXTAREA/.test(activo.tagName)) return;
      fetch(window.location.href, { credentials: 'same-origin', headers: { 'X-Requested-With': 'fetch' } })
        .then(function (r) { return r.ok ? r.text() : null; })
        .then(function (html) {
          if (!html || document.querySelector('[data-lote] [name=ids]:checked')) return;
          var nuevas = new DOMParser().parseFromString(html, 'text/html').querySelectorAll('[data-vivo]');
          if (nuevas.length !== zonas.length) return;
          zonas.forEach(function (zona, i) { zona.innerHTML = nuevas[i].innerHTML; });
        })
        .catch(function () {});
    }, 30000);
  }
})();
