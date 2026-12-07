// Incluir este archivo en index.html después de app.js.
// La sesión real se valida en el servidor; este control solo mejora la navegación.
(async function iniciarControlDeSesion() {
  const respuesta = await fetch('/api/perfil');
  if (respuesta.status === 401) {
    window.location.replace('/login.html');
    return;
  }
  if (!respuesta.ok) {
    console.error('No fue posible comprobar la sesión.');
    return;
  }

  const perfil = await respuesta.json();
  const listaNavegacion = document.querySelector('nav ul');
  if (!listaNavegacion) return;

  const item = document.createElement('li');
  const boton = document.createElement('button');
  boton.type = 'button';
  boton.id = 'btn-logout';
  boton.textContent = `Cerrar sesión (${perfil.usuario})`;
  boton.addEventListener('click', async () => {
    boton.disabled = true;
    try {
      const salida = await fetch('/api/logout', { method: 'POST' });
      if (!salida.ok) throw new Error('El servidor no pudo cerrar la sesión.');
      window.location.replace('/login.html');
    } catch (error) {
      boton.disabled = false;
      alert('No se pudo cerrar la sesión. Inténtalo de nuevo.');
      console.error(error);
    }
  });
  item.appendChild(boton);
  listaNavegacion.appendChild(item);
})();
