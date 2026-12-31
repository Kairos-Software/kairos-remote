// Entrada 054: botón para ver u ocultar lo escrito en cada campo de contraseña del panel (también en el ingreso).
(function () {
  'use strict';
  function preparar(campo) {
    if (campo.dataset.conOjo) return;
    campo.dataset.conOjo = '1';
    const caja = document.createElement('span');
    caja.className = 'con-ojo';
    campo.parentNode.insertBefore(caja, campo);
    caja.appendChild(campo);
    const boton = document.createElement('button');
    boton.type = 'button';
    boton.className = 'ver-clave';
    const uso = document.createElementNS('http://www.w3.org/2000/svg', 'use');
    const icono = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    icono.setAttribute('class', 'ico s');
    icono.setAttribute('aria-hidden', 'true');
    icono.appendChild(uso);
    boton.appendChild(icono);
    function pintar(visible) {
      const texto = visible ? 'Ocultar contraseña' : 'Mostrar contraseña';
      boton.setAttribute('aria-label', texto);
      boton.title = texto;
      boton.setAttribute('aria-pressed', String(visible));
      uso.setAttribute('href', visible ? '#i-ojo-no' : '#i-ojo');
    }
    boton.addEventListener('click', function () {
      const visible = campo.type === 'password';
      campo.type = visible ? 'text' : 'password';
      pintar(visible);
      campo.focus();
    });
    pintar(false);
    caja.appendChild(boton);
  }
  document.querySelectorAll('input[type="password"]').forEach(preparar);
  // Antes de enviar vuelve a ocultarse: el navegador no la guarda como texto común.
  document.addEventListener('submit', function (evento) {
    evento.target.querySelectorAll('input[data-con-ojo]').forEach(function (campo) {
      campo.type = 'password';
      const boton = campo.parentNode.querySelector('.ver-clave');
      if (boton) boton.setAttribute('aria-pressed', 'false');
    });
  }, true);
})();
