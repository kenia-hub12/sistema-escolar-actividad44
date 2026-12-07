'use strict';

const tbody = document.querySelector('#usuarios-body');
const form = document.querySelector('#formulario-usuario');
const formCard = document.querySelector('#form-card');
const alertBox = document.querySelector('#alerta');
const searchInput = document.querySelector('#busqueda');
const countLabel = document.querySelector('#contador');
const roleInput = document.querySelector('#form-rol');

let usuarios = [];
let filtro = '';
let modo = 'crear';
let editando = null;
let usuarioActual = '';
let timeoutAlerta = null;

const campo = (id) => document.querySelector(id);
const valor = (id) => campo(id).value.trim();

function mostrarAlerta(texto, tipo = 'info') {
  alertBox.textContent = texto;
  alertBox.className = `alert alert-${tipo}`;
  alertBox.hidden = false;
  if (timeoutAlerta) clearTimeout(timeoutAlerta);
  timeoutAlerta = setTimeout(() => { alertBox.hidden = true; }, 4500);
}

async function leerRespuesta(response) {
  const data = await response.json().catch(() => ({}));
  if (response.status === 401) {
    window.location.href = '/login.html';
    throw new Error('La sesión expiró. Inicia sesión nuevamente.');
  }
  if (response.status === 403) {
    throw new Error(data.error || 'Acceso denegado. Se requiere rol administrador.');
  }
  if (!response.ok) throw new Error(data.error || `Error HTTP ${response.status}`);
  return data;
}

async function verificarSesion() {
  try {
    const response = await fetch('/api/perfil');
    const perfil = await leerRespuesta(response);
    if (perfil.rol !== 'admin' && perfil.rol !== 'administrador') {
      mostrarAlerta('Acceso denegado: este panel es solo para administradores.', 'error');
      setTimeout(() => { window.location.href = '/login.html'; }, 1200);
      return false;
    }
    usuarioActual = perfil.usuario;
    campo('#admin-nombre').textContent = `${perfil.usuario} · Administrador`;
    return true;
  } catch (error) {
    if (!window.location.pathname.endsWith('/login.html')) {
      mostrarAlerta(error.message || 'No se pudo verificar la sesión.', 'error');
      setTimeout(() => { window.location.href = '/login.html'; }, 900);
    }
    return false;
  }
}

async function cargarUsuarios() {
  tbody.replaceChildren();
  const loading = document.createElement('tr');
  const cell = document.createElement('td');
  cell.colSpan = 4;
  cell.className = 'empty-cell';
  cell.textContent = 'Cargando usuarios…';
  loading.appendChild(cell);
  tbody.appendChild(loading);
  try {
    const response = await fetch('/api/usuarios');
    usuarios = await leerRespuesta(response);
    renderizarTabla();
  } catch (error) {
    countLabel.textContent = 'No se pudieron cargar los usuarios';
    mostrarAlerta(error.message || 'No se pudieron cargar usuarios.', 'error');
    tbody.replaceChildren();
    const row = document.createElement('tr');
    const td = document.createElement('td');
    td.colSpan = 4;
    td.className = 'empty-cell';
    td.textContent = error.message || 'Error al cargar usuarios.';
    row.appendChild(td);
    tbody.appendChild(row);
  }
}

function crearCelda(texto, clase = '') {
  const td = document.createElement('td');
  td.textContent = texto || '—';
  if (clase) td.className = clase;
  return td;
}

function renderizarTabla() {
  tbody.replaceChildren();
  const consulta = filtro.toLocaleLowerCase();
  const filtrados = usuarios.filter((u) =>
    [u.nombre, u.usuario, u.rol].some((dato) =>
      String(dato || '').toLocaleLowerCase().includes(consulta)));
  countLabel.textContent = `${filtrados.length} de ${usuarios.length} usuario${usuarios.length === 1 ? '' : 's'}`;

  if (filtrados.length === 0) {
    const row = document.createElement('tr');
    const td = document.createElement('td');
    td.colSpan = 4;
    td.className = 'empty-cell';
    td.textContent = usuarios.length ? 'No hay resultados para esa búsqueda.' : 'No hay usuarios registrados.';
    row.appendChild(td);
    tbody.appendChild(row);
    return;
  }

  for (const user of filtrados) {
    const row = document.createElement('tr');
    row.dataset.usuario = user.usuario;

    const nameCell = document.createElement('td');
    const name = document.createElement('span');
    name.className = 'user-name';
    name.textContent = user.nombre || 'Sin nombre';
    const secondary = document.createElement('small');
    secondary.textContent = user.rol === 'alumno'
      ? (user.matricula ? `Matrícula: ${user.matricula}` : 'Cuenta de alumno')
      : user.rol === 'maestro'
        ? (user.especialidad || 'Cuenta de maestro')
        : (user.departamento || 'Cuenta administrativa');
    name.appendChild(secondary);
    nameCell.appendChild(name);
    row.appendChild(nameCell);
    row.appendChild(crearCelda(user.usuario));

    const roleCell = document.createElement('td');
    const roleSelect = document.createElement('select');
    roleSelect.className = 'role-select';
    roleSelect.setAttribute('aria-label', `Rol de ${user.usuario}`);
    for (const [role, label] of [['alumno', 'Alumno'], ['maestro', 'Maestro'], ['admin', 'Administrador']]) {
      const option = document.createElement('option');
      option.value = role;
      option.textContent = label;
      option.selected = role === user.rol || (role === 'admin' && user.rol === 'administrador');
      roleSelect.appendChild(option);
    }
    if (user.usuario === usuarioActual) {
      roleSelect.disabled = true;
      roleSelect.title = 'No puedes cambiar tu propio rol.';
    } else {
      roleSelect.addEventListener('change', () => cambiarRol(user.usuario, roleSelect.value));
    }
    roleCell.appendChild(roleSelect);
    row.appendChild(roleCell);

    const actions = document.createElement('td');
    const actionsWrap = document.createElement('div');
    actionsWrap.className = 'row-actions';
    const editButton = document.createElement('button');
    editButton.type = 'button';
    editButton.className = 'action-button';
    editButton.textContent = 'Editar';
    editButton.dataset.action = 'edit';
    editButton.dataset.usuario = user.usuario;
    const deleteButton = document.createElement('button');
    deleteButton.type = 'button';
    deleteButton.className = 'action-button delete';
    deleteButton.textContent = 'Eliminar';
    deleteButton.dataset.action = 'delete';
    deleteButton.dataset.usuario = user.usuario;
    if (user.usuario === usuarioActual) {
      deleteButton.disabled = true;
      deleteButton.title = 'No puedes eliminar tu propia cuenta.';
    }
    actionsWrap.append(editButton, deleteButton);
    actions.appendChild(actionsWrap);
    row.appendChild(actions);
    tbody.appendChild(row);
  }
}

function actualizarCamposRol() {
  const role = roleInput.value;
  document.querySelectorAll('.role-field').forEach((element) => {
    element.hidden = !element.dataset.roles.split(',').includes(role);
  });
}

function limpiarDatosEspecificos() {
  ['#form-matricula', '#form-carrera', '#form-especialidad', '#form-numero-empleado', '#form-departamento']
    .forEach((id) => { campo(id).value = ''; });
}

function abrirNuevo() {
  modo = 'crear';
  editando = null;
  form.reset();
  limpiarDatosEspecificos();
  roleInput.disabled = false;
  campo('#form-usuario').readOnly = false;
  campo('#form-contrasena').required = true;
  campo('#password-required').hidden = false;
  campo('#form-titulo').textContent = 'Nuevo usuario';
  campo('#btn-guardar').textContent = 'Registrar usuario';
  actualizarCamposRol();
  formCard.hidden = false;
  campo('#form-nombre').focus();
}

function abrirEdicion(username) {
  const user = usuarios.find((item) => item.usuario === username);
  if (!user) return;
  modo = 'editar';
  editando = username;
  form.reset();
  limpiarDatosEspecificos();
  campo('#form-nombre').value = user.nombre || '';
  campo('#form-usuario').value = user.usuario;
  campo('#form-usuario').readOnly = true;
  campo('#form-contrasena').value = '';
  campo('#form-contrasena').required = false;
  campo('#password-required').hidden = true;
  campo('#form-rol').value = user.rol === 'administrador' ? 'admin' : user.rol;
  roleInput.disabled = username === usuarioActual;
  campo('#form-matricula').value = user.matricula || '';
  campo('#form-carrera').value = user.carrera || '';
  campo('#form-especialidad').value = user.especialidad || '';
  campo('#form-numero-empleado').value = user.numeroEmpleado || '';
  campo('#form-departamento').value = user.departamento || '';
  campo('#form-titulo').textContent = `Editar usuario: ${user.usuario}`;
  campo('#btn-guardar').textContent = 'Guardar cambios';
  actualizarCamposRol();
  formCard.hidden = false;
  campo('#form-nombre').focus();
}

function cerrarFormulario() {
  form.reset();
  limpiarDatosEspecificos();
  modo = 'crear';
  editando = null;
  campo('#form-usuario').readOnly = false;
  campo('#form-contrasena').required = true;
  campo('#password-required').hidden = false;
  roleInput.disabled = false;
  formCard.hidden = true;
  actualizarCamposRol();
}

function leerDatosFormulario() {
  return {
    nombre: valor('#form-nombre'),
    usuario: valor('#form-usuario'),
    contrasena: campo('#form-contrasena').value,
    rol: roleInput.value,
    matricula: valor('#form-matricula'),
    carrera: valor('#form-carrera'),
    especialidad: valor('#form-especialidad'),
    numeroEmpleado: valor('#form-numero-empleado'),
    departamento: valor('#form-departamento')
  };
}

async function guardarUsuario(event) {
  event.preventDefault();
  const data = leerDatosFormulario();
  if (!data.nombre || !data.usuario) {
    mostrarAlerta('Completa el nombre y el usuario.', 'error');
    return;
  }
  if (!/^[A-Za-z0-9._-]+$/.test(data.usuario)) {
    mostrarAlerta('El usuario solo puede contener letras, números, punto, guion y guion bajo; no uses espacios.', 'error');
    return;
  }
  if (modo === 'crear' && !data.contrasena) {
    mostrarAlerta('La contraseña es obligatoria al registrar una cuenta.', 'error');
    campo('#form-contrasena').focus();
    return;
  }
  if (modo === 'editar') {
    const original = usuarios.find((user) => user.usuario === editando);
    const rolAnterior = original?.rol === 'administrador' ? 'admin' : original?.rol;
    if (original && data.rol !== rolAnterior &&
        !window.confirm(`¿Confirmas cambiar el rol de ${editando} de "${rolAnterior}" a "${data.rol}"?`)) {
      return;
    }
  }

  const button = campo('#btn-guardar');
  button.disabled = true;
  button.textContent = 'Guardando…';
  try {
    const editing = modo === 'editar';
    const endpoint = editing ? `/api/usuarios/${encodeURIComponent(editando)}` : '/api/usuarios';
    const response = await fetch(endpoint, {
      method: editing ? 'PUT' : 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(data)
    });
    await leerRespuesta(response);
    mostrarAlerta(editing ? 'Cambios guardados correctamente.' : 'Usuario registrado correctamente.', 'success');
    cerrarFormulario();
    await cargarUsuarios();
  } catch (error) {
    mostrarAlerta(error.message || 'No se pudo guardar el usuario.', 'error');
  } finally {
    button.disabled = false;
    button.textContent = modo === 'editar' ? 'Guardar cambios' : 'Registrar usuario';
  }
}

async function eliminarUsuario(username) {
  const user = usuarios.find((item) => item.usuario === username);
  if (!user || username === usuarioActual) return;
  if (!window.confirm(`¿Eliminar a ${user.nombre} (${user.usuario})? Esta acción no se puede deshacer.`)) return;
  try {
    const response = await fetch(`/api/usuarios/${encodeURIComponent(username)}`, { method: 'DELETE' });
    await leerRespuesta(response);
    mostrarAlerta(`Se eliminó la cuenta ${username}.`, 'success');
    await cargarUsuarios();
  } catch (error) {
    mostrarAlerta(error.message || 'No se pudo eliminar la cuenta.', 'error');
  }
}

async function cambiarRol(username, nuevoRol) {
  const user = usuarios.find((item) => item.usuario === username);
  if (!user || username === usuarioActual) {
    await cargarUsuarios();
    return;
  }
  const anteriores = user.rol === 'administrador' ? 'admin' : user.rol;
  const confirmacion = `¿Cambiar el rol de ${username} de "${anteriores}" a "${nuevoRol}"? El cambio se aplicará al iniciar una nueva sesión.`;
  if (!window.confirm(confirmacion)) {
    await cargarUsuarios();
    return;
  }
  try {
    const response = await fetch(`/api/usuarios/${encodeURIComponent(username)}/rol`, {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ rol: nuevoRol })
    });
    await leerRespuesta(response);
    mostrarAlerta(`Rol de ${username} actualizado a ${nuevoRol}.`, 'success');
  } catch (error) {
    mostrarAlerta(error.message || 'No se pudo cambiar el rol.', 'error');
  } finally {
    await cargarUsuarios();
  }
}

async function cerrarSesion() {
  campo('#btn-logout').disabled = true;
  try {
    await fetch('/api/logout', { method: 'POST' });
  } finally {
    window.location.href = '/login.html';
  }
}

function conectarEventos() {
  campo('#btn-nuevo').addEventListener('click', abrirNuevo);
  campo('#btn-actualizar').addEventListener('click', cargarUsuarios);
  campo('#btn-cancelar').addEventListener('click', cerrarFormulario);
  campo('#btn-cerrar-form').addEventListener('click', cerrarFormulario);
  campo('#btn-logout').addEventListener('click', cerrarSesion);
  form.addEventListener('submit', guardarUsuario);
  roleInput.addEventListener('change', actualizarCamposRol);
  searchInput.addEventListener('input', () => {
    filtro = searchInput.value.trim();
    renderizarTabla();
  });
  tbody.addEventListener('click', (event) => {
    const button = event.target.closest('button[data-action]');
    if (!button) return;
    if (button.dataset.action === 'edit') abrirEdicion(button.dataset.usuario);
    if (button.dataset.action === 'delete') eliminarUsuario(button.dataset.usuario);
  });
}

document.addEventListener('DOMContentLoaded', async () => {
  if (!(await verificarSesion())) return;
  conectarEventos();
  actualizarCamposRol();
  await cargarUsuarios();
});
