const formLogin = document.querySelector('#form-login');
const usuarioInput = document.querySelector('#usuario');
const contrasenaInput = document.querySelector('#contrasena');
const botonLogin = document.querySelector('#btn-login');
const mensaje = document.querySelector('#login-mensaje');
const panelSesion = document.querySelector('#session-panel');
const estadoSesion = document.querySelector('#session-state');
const botonLogout = document.querySelector('#btn-logout');
const botonMostrarContrasena = document.querySelector('#toggle-password');

botonMostrarContrasena.addEventListener('click', () => {
  const estaVisible = contrasenaInput.type === 'text';

  contrasenaInput.type = estaVisible ? 'password' : 'text';
  botonMostrarContrasena.textContent = estaVisible
    ? 'Mostrar contraseña'
    : 'Ocultar contraseña';
  botonMostrarContrasena.setAttribute('aria-pressed', String(!estaVisible));
});

function mostrarSesion(perfil) {
  formLogin.hidden = true;
  panelSesion.hidden = false;
  estadoSesion.textContent = `Sesión activa: ${perfil.usuario} · Rol: ${perfil.rol}.`;
  mensaje.textContent = '';
  mensaje.className = 'message';
}

function mostrarFormulario() {
  panelSesion.hidden = true;
  formLogin.hidden = false;
}

async function consultarPerfil() {
  try {
    const response = await fetch('/api/perfil');
    if (response.status === 401) return;
    if (!response.ok) throw new Error('No se pudo verificar la sesión.');
    const perfil = await response.json();
    if (perfil.rol === 'admin' || perfil.rol === 'administrador') {
      window.location.href = '/admin.html';
      return;
    }
    mostrarSesion(perfil);
  } catch (error) {
    // La página de login sigue disponible aunque la verificación inicial falle.
    console.warn(error);
  }
}

formLogin.addEventListener('submit', async (event) => {
  event.preventDefault();
  const usuario = usuarioInput.value.trim();
  const contrasena = contrasenaInput.value;

  mensaje.className = 'message';
  if (!usuario || !contrasena) {
    mensaje.textContent = 'Ingresa tu usuario y contraseña.';
    mensaje.classList.add('error');
    return;
  }

  botonLogin.disabled = true;
  mensaje.textContent = 'Verificando credenciales…';
  mensaje.classList.add('info');

  try {
    const response = await fetch('/api/login', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      // En mismo origen, el navegador guarda Set-Cookie y la reenvía automáticamente.
      body: JSON.stringify({ usuario, contrasena })
    });
    const resultado = await response.json();

    if (!response.ok) {
      mensaje.textContent = response.status === 401
        ? 'Credenciales inválidas.'
        : (resultado.error || 'No fue posible iniciar sesión.');
      mensaje.className = 'message error';
      contrasenaInput.value = '';
      contrasenaInput.focus();
      return;
    }

    // No se accede a document.cookie: sessionId está protegida con HttpOnly.
    const perfilResponse = await fetch('/api/perfil');
    if (!perfilResponse.ok) throw new Error('No se pudo validar la sesión creada.');
    const perfil = await perfilResponse.json();
    if (perfil.rol === 'admin' || perfil.rol === 'administrador') {
      window.location.href = '/admin.html';
      return;
    }
    mostrarSesion(perfil);
    formLogin.reset();
  } catch (error) {
    mensaje.textContent = 'No se pudo conectar con el servidor. Inténtalo de nuevo.';
    mensaje.className = 'message error';
  } finally {
    botonLogin.disabled = false;
  }
});

botonLogout.addEventListener('click', async () => {
  botonLogout.disabled = true;
  estadoSesion.textContent = 'Cerrando sesión…';
  try {
    const response = await fetch('/api/logout', { method: 'POST' });
    if (!response.ok) throw new Error('No se pudo cerrar la sesión.');
    mostrarFormulario();
    mensaje.textContent = 'Sesión cerrada correctamente.';
    mensaje.className = 'message success';
    contrasenaInput.value = '';
    usuarioInput.focus();
  } catch (error) {
    estadoSesion.textContent = 'No se pudo cerrar la sesión. Inténtalo de nuevo.';
  } finally {
    botonLogout.disabled = false;
  }
});

consultarPerfil();
