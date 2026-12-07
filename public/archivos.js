(() => {
  'use strict';

  const MAX_BYTES = 10 * 1024 * 1024;
  const EXTENSIONES = new Set(['pdf', 'png', 'jpg', 'jpeg', 'gif', 'txt', 'csv', 'doc', 'docx', 'xls', 'xlsx', 'ppt', 'pptx', 'zip']);
  const $ = (selector) => document.querySelector(selector);
  const alerta = $('#alerta');
  const formulario = $('#formulario-subida');
  const entradaArchivo = $('#archivo');
  const cuerpoLista = $('#lista-archivos');

  function mostrarAlerta(mensaje, tipo = 'success') {
    alerta.textContent = mensaje;
    alerta.className = `alert ${tipo}`;
    alerta.hidden = false;
    alerta.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
  }

  async function api(url, opciones = {}) {
    const respuesta = await fetch(url, { credentials: 'same-origin', ...opciones });
    const tipo = respuesta.headers.get('content-type') || '';
    const datos = tipo.includes('application/json')
      ? await respuesta.json()
      : await respuesta.text();
    if (!respuesta.ok) {
      const mensaje = typeof datos === 'object' && datos !== null
        ? (datos.error || 'La solicitud no pudo completarse.')
        : (datos || 'La solicitud no pudo completarse.');
      throw new Error(mensaje);
    }
    return datos;
  }

  function formatearTamano(bytes) {
    if (bytes < 1024) return `${bytes} B`;
    if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
    return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
  }

  function extension(nombre) {
    const punto = nombre.lastIndexOf('.');
    return punto >= 0 ? nombre.slice(punto + 1).toUpperCase() : 'FILE';
  }

  function crearCeldaArchivo(archivo) {
    const fila = document.createElement('tr');
    const celdaArchivo = document.createElement('td');
    const contenedor = document.createElement('div');
    contenedor.className = 'file-cell';
    const icono = document.createElement('span');
    icono.className = 'file-icon';
    icono.textContent = extension(archivo.nombre).slice(0, 5);
    const detalles = document.createElement('span');
    const nombre = document.createElement('span');
    nombre.className = 'file-name';
    nombre.textContent = archivo.nombre;
    const subtitulo = document.createElement('span');
    subtitulo.className = 'file-subtitle';
    subtitulo.textContent = archivo.mime || 'Archivo';
    detalles.append(nombre, subtitulo);
    contenedor.append(icono, detalles);
    celdaArchivo.append(contenedor);

    const celdaTamano = document.createElement('td');
    celdaTamano.textContent = formatearTamano(Number(archivo.tamano) || 0);
    const celdaFecha = document.createElement('td');
    celdaFecha.textContent = archivo.fecha || '—';
    const celdaUsuario = document.createElement('td');
    celdaUsuario.textContent = archivo.usuario || '—';
    const celdaAccion = document.createElement('td');
    celdaAccion.className = 'action-column';
    const enlace = document.createElement('a');
    enlace.className = 'download-link';
    enlace.href = `/archivo/${encodeURIComponent(String(archivo.id))}`;
    enlace.textContent = 'Descargar ↓';
    enlace.setAttribute('aria-label', `Descargar ${archivo.nombre}`);
    celdaAccion.append(enlace);
    fila.append(celdaArchivo, celdaTamano, celdaFecha, celdaUsuario, celdaAccion);
    return fila;
  }

  async function cargarArchivos() {
    const boton = $('#btn-actualizar');
    boton.disabled = true;
    $('#contador').textContent = 'Actualizando lista…';
    try {
      const archivos = await api('/api/archivos');
      cuerpoLista.replaceChildren();
      if (!Array.isArray(archivos) || archivos.length === 0) {
        const fila = document.createElement('tr');
        const celda = document.createElement('td');
        celda.colSpan = 5;
        celda.className = 'empty-cell';
        celda.textContent = 'Todavía no hay archivos. Cuando alguien comparta un material, aparecerá aquí.';
        fila.append(celda);
        cuerpoLista.append(fila);
      } else {
        archivos.forEach((archivo) => cuerpoLista.append(crearCeldaArchivo(archivo)));
      }
      $('#contador').textContent = `${archivos.length} ${archivos.length === 1 ? 'archivo disponible' : 'archivos disponibles'}`;
    } catch (error) {
      $('#contador').textContent = 'No se pudo cargar la lista.';
      if (error.message.toLowerCase().includes('autenticado')) {
        window.location.assign('/login.html');
        return;
      }
      mostrarAlerta(error.message, 'error');
    } finally {
      boton.disabled = false;
    }
  }

  function actualizarSeleccion() {
    const archivo = entradaArchivo.files && entradaArchivo.files[0];
    $('#nombre-seleccionado').textContent = archivo ? archivo.name : 'Elige un archivo de tu dispositivo';
    $('#tamano-seleccionado').textContent = archivo
      ? `${formatearTamano(archivo.size)} · ${extension(archivo.name)}`
      : 'No se ha seleccionado ningún archivo.';
  }

  async function cargarPerfil() {
    try {
      const perfil = await api('/api/perfil');
      const nombre = perfil.usuario || 'Sesión activa';
      const rol = perfil.rol || '';
      $('#identidad').textContent = rol ? `${nombre} · ${rol}` : nombre;
      const rolCanonico = rol.toLowerCase() === 'administrador' ? 'admin' : rol.toLowerCase();
      if (rolCanonico === 'admin') $('#enlace-admin').hidden = false;
      if (rolCanonico === 'admin' || rolCanonico === 'maestro') $('#seccion-subir').hidden = false;
    } catch (error) {
      window.location.assign('/login.html');
      throw error;
    }
  }

  formulario.addEventListener('submit', async (evento) => {
    evento.preventDefault();
    alerta.hidden = true;
    const archivo = entradaArchivo.files && entradaArchivo.files[0];
    if (!archivo) {
      mostrarAlerta('Selecciona un archivo primero.', 'error');
      return;
    }
    if (archivo.size > MAX_BYTES) {
      mostrarAlerta('El archivo supera el límite de 10 MB.', 'error');
      return;
    }
    const ext = archivo.name.includes('.') ? archivo.name.split('.').pop().toLowerCase() : '';
    if (!EXTENSIONES.has(ext)) {
      mostrarAlerta('Ese tipo de archivo no está permitido.', 'error');
      return;
    }

    const boton = $('#btn-subir');
    boton.disabled = true;
    boton.textContent = 'Subiendo…';
    $('#progreso').hidden = false;
    try {
      const datos = new FormData();
      datos.append('archivo', archivo, archivo.name);
      const resultado = await api('/api/subir', { method: 'POST', body: datos });
      formulario.reset();
      actualizarSeleccion();
      mostrarAlerta(`Se subió “${resultado.nombre}” correctamente.`);
      await cargarArchivos();
    } catch (error) {
      mostrarAlerta(error.message, 'error');
    } finally {
      boton.disabled = false;
      boton.textContent = 'Subir archivo';
      $('#progreso').hidden = true;
    }
  });

  entradaArchivo.addEventListener('change', actualizarSeleccion);
  $('#btn-actualizar').addEventListener('click', cargarArchivos);
  $('#btn-logout').addEventListener('click', async () => {
    const boton = $('#btn-logout');
    boton.disabled = true;
    try { await api('/api/logout', { method: 'POST' }); }
    catch (_) { /* La sesión puede haber expirado; en ambos casos se vuelve al login. */ }
    window.location.assign('/login.html');
  });

  const dropZone = document.querySelector('.drop-zone');
  for (const evento of ['dragenter', 'dragover']) {
    dropZone.addEventListener(evento, (e) => { e.preventDefault(); dropZone.classList.add('dragging'); });
  }
  for (const evento of ['dragleave', 'drop']) {
    dropZone.addEventListener(evento, (e) => { e.preventDefault(); dropZone.classList.remove('dragging'); });
  }
  dropZone.addEventListener('drop', (e) => {
    const archivos = e.dataTransfer && e.dataTransfer.files;
    if (!archivos || !archivos.length) return;
    const transferencia = new DataTransfer();
    transferencia.items.add(archivos[0]);
    entradaArchivo.files = transferencia.files;
    actualizarSeleccion();
  });

  (async () => {
    try {
      await cargarPerfil();
      await cargarArchivos();
    } catch (_) { /* cargarPerfil ya redirigió al login. */ }
  })();
})();
