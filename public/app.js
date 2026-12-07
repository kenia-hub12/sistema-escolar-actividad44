const formLogin = document.querySelector('#form-login');

if (formLogin) {
  formLogin.addEventListener('submit', async (event) => {
    event.preventDefault();

    const usuarioInput = document.querySelector('#usuario');
    const contrasenaInput = document.querySelector('#contrasena');
    const boton = document.querySelector('#btn-login');
    const mensaje = document.querySelector('#login-mensaje');
    const usuario = usuarioInput.value.trim();
    const contrasena = contrasenaInput.value;

    mensaje.className = 'message';
    if (!usuario || !contrasena) {
      mensaje.textContent = 'Ingresa tu usuario y contraseña.';
      mensaje.classList.add('error');
      return;
    }

    boton.disabled = true;
    mensaje.textContent = 'Verificando credenciales…';
    mensaje.classList.add('info');

    try {
      const response = await fetch('/api/login', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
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

      // El endpoint valida credenciales, pero esta actividad aún no implementa
      // sesiones ni tokens para proteger solicitudes posteriores.
      mensaje.textContent = `Bienvenida/o, ${resultado.nombre}. Rol: ${resultado.rol}.`;
      mensaje.className = 'message success';
      formLogin.reset();
    } catch (error) {
      mensaje.textContent = 'No se pudo conectar con el servidor. Inténtalo de nuevo.';
      mensaje.className = 'message error';
    } finally {
      boton.disabled = false;
    }
  });
}
