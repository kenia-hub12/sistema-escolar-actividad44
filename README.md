# 🏫 Activity 43 — School Management Server Documentation

> **A documented C++17 school-management server with a modular architecture, SQLite persistence, role-based access, and a browser interface.**
>
> This activity documents the project delivered in Activity 42. It adds a complete README, Doxygen comments, architecture notes, and a changelog; it does **not** intentionally change application behavior.

---

## 📚 Table of contents

- [Project description](#-project-description)
- [Objective](#-objective)
- [Features](#-features)
- [Screenshots](#-screenshots)
- [Technology stack](#-technology-stack)
- [Requirements](#-requirements)
- [Installation](#-installation)
- [Build and run](#-build-and-run)
- [Project structure](#-project-structure)
- [How to use](#-how-to-use)
- [API reference](#-api-reference)
- [Data formats](#-data-formats)
- [Architecture and code documentation](#-architecture-and-code-documentation)
- [Verification](#-verification)
- [Known limitations and security](#-known-limitations-and-security)
- [Author](#-author)
- [License](#-license)
- [Acknowledgements](#-acknowledgements)

---

## 📖 Project description

The **School Management Server** is an educational web application. Its backend is written in C++17 using TCP sockets and a small HTTP implementation; its browser interface uses HTML, CSS, and vanilla JavaScript. SQLite stores user accounts, while uploaded files and their index are kept outside the public web directory.

The codebase was split into modules in Activity 42. Activity 43 focuses on explaining how to install, build, run, and use those modules, and on documenting the main C++ interfaces with Doxygen-style comments.

## 🎯 Objective

The project is designed to practice and demonstrate:

- Object-oriented programming, encapsulation, inheritance, and polymorphism.
- A modular C++ server organized into headers and implementation files.
- HTTP request handling, routes, sessions, and role-based authorization.
- SQLite access and basic user CRUD operations.
- A browser-based login, administrator panel, and file library.
- Technical communication: README writing, API and data documentation, changelog maintenance, and Doxygen comments.

## ✨ Features

- 🔐 Login and logout using an `HttpOnly` session cookie.
- 👥 Three account roles: `alumno` (student), `maestro` (teacher), and `admin` (administrator).
- 🛡️ Server-side route authorization; routes without an explicit permission rule are denied.
- 🧑‍💼 Administrator panel for listing, creating, editing, deleting, and changing the role of accounts.
- 📁 Authenticated file listing and download; administrators and teachers can upload permitted files.
- 🗄️ SQLite user persistence and a plain-text index for upload metadata.
- 🧩 Separate modules for the server, API controller, router, HTTP helpers, user model, database, sessions, and file repository.
- 📐 Doxygen configuration and a Mermaid architecture diagram.

## 📸 Screenshots

These are screenshots of the **actual application**. The login image is a clean capture with empty fields; the administrator directory and file-library images were supplied from the project owner's local system and show its registered accounts and uploaded `Presentación.pdf`. Both user-provided images are cropped to the application area to omit browser tabs and the desktop while preserving the full interface content. No database, password, or session cookie is included in the package.

### Login page

![School server login page](docs/screenshots/login.png)

### Administrator user directory

![Administrator panel showing the project's registered users and roles](docs/screenshots/admin-users.png)

### Shared file library

![Authenticated file library showing the uploaded Presentación.pdf](docs/screenshots/file-library.png)

> The login capture remains a clean sample screen. The administrator and file-library captures now match the accounts and file shown in the project owner's screenshots. Do not expose passwords or session cookies in any additional captures.

## 🛠️ Technology stack

| Area | Technology |
|---|---|
| Backend | C++17, TCP sockets (POSIX on Linux; Winsock declarations for Windows) |
| HTTP / API | Project-local request parsing and response helpers; no external web framework |
| Database | SQLite 3, accessed through the SQLite C API |
| Frontend | HTML5, CSS3, vanilla JavaScript |
| Build | GNU Make and `g++` |
| Documentation | Markdown, Doxygen comments, Mermaid |

## 📦 Requirements

The build instructions below target **Linux Mint, Ubuntu, or Debian**:

- `g++` with C++17 support.
- `make`.
- SQLite development headers and library (`libsqlite3-dev`).
- A modern web browser.
- An available TCP port `8080`.

Install the compiler and SQLite development dependency if needed:

```bash
sudo apt update
sudo apt install build-essential libsqlite3-dev
```

The source contains conditional Winsock support, but the included Makefile and the commands in this README are for Linux/Unix-like systems. A native Windows build needs a separately configured Windows toolchain and SQLite library.

## 🚀 Installation

1. Extract or copy the `Actividad43` folder to a location you can edit.
2. Open a terminal in the project root—the directory containing `Makefile`, `src/`, `include/`, and `public/`.
3. Install the requirements above.
4. **Preserve your existing project data.** The package intentionally does not ship a personal `data/sistema.db` or a real upload index. If you are continuing from Activity 42, copy your own database and existing uploads into this fresh copy before starting it. Adjust the source path to match your computer:

   ```bash
   mkdir -p data/uploads
   cp -n /path/to/your/Actividad42/data/sistema.db data/sistema.db
   cp -an /path/to/your/Actividad42/data/uploads/. data/uploads/
   ```

   `cp -n` avoids replacing a database already present in this folder. `cp -an` copies the existing upload index and file bytes without overwriting same-name files. Run the upload-copy command only for a fresh Activity 43 folder; back up any existing destination data first. If you do not have a database yet, the server creates the `usuarios` table and upload index automatically, but it does not create a default account; an account must already exist to sign in.

## ▶️ Build and run

Run these commands from the project root:

```bash
make clean
make
./servidor
```

A successful start prints a database-ready message and then:

```text
Servidor escuchando en http://localhost:8080
```

Open the login page directly:

- Login: <http://localhost:8080/login.html>
- Admin panel (administrator session required): <http://localhost:8080/admin.html>
- File library (signed-in session required): <http://localhost:8080/archivos.html>

Sign in with an account already present in your own `data/sistema.db`. There is **no shared default username or password**. Stop the server in the terminal with `Ctrl+C`.

To build without Make, use this alternative from the project root:

```bash
g++ -std=c++17 -Wall -Wextra -Wpedantic -Iinclude src/*.cpp -lsqlite3 -o servidor
```

To remove the executable and intermediate object files:

```bash
make clean
```

### Common setup issues

- **`sqlite3.h: No such file or directory`:** install `libsqlite3-dev`, then compile again.
- **`No rule to make target` / no Makefile found:** change directory to the project root (`cd /path/to/Actividad43`) before running `make`.
- **Port already in use:** stop the other server instance or change `PUERTO_PREDETERMINADO` in `include/AppConfig.h`, then rebuild.
- **`Credenciales inválidas`:** confirm that the server is opening the intended `data/sistema.db`; its database path is relative to the current working directory.
- **Browser cannot connect:** leave the server running in the terminal and use the same port shown in its startup message.

## 🗂️ Project structure

```text
Actividad43/
├── src/                              # C++ implementations
│   ├── main.cpp                      # Program entry point
│   ├── Servidor.cpp                  # TCP listener and HTTP request lifecycle
│   ├── ControladorAPI.cpp            # Authentication, API, CRUD, and downloads
│   ├── Router.cpp                    # Role/method authorization rules
│   ├── HTTP.cpp                      # HTTP, JSON, multipart, and path helpers
│   ├── Usuario.cpp                   # User hierarchy and JSON/menu behavior
│   ├── BaseDatosSQL.cpp              # SQLite schema and user persistence
│   ├── RepositorioArchivos.cpp       # Private file storage and index
│   └── Sesiones.cpp                  # In-memory session lifecycle
├── include/                          # Public declarations and shared config
│   ├── AppConfig.h                   # Port, paths, and request/file limits
│   ├── Platform.h                    # POSIX/Winsock declarations
│   ├── Servidor.h
│   ├── ControladorAPI.h
│   ├── Router.h
│   ├── HTTP.h
│   ├── Usuario.h
│   ├── BaseDatosSQL.h
│   ├── RepositorioArchivos.h
│   └── Sesiones.h
├── public/                           # Login, admin, file pages, CSS, and JS
├── data/
│   ├── sistema.db                    # Local SQLite database (not distributed)
│   └── uploads/                      # Private files; index.txt is created as needed
├── docs/
│   ├── architecture.md               # Module and request-flow diagram
│   ├── screenshots/                  # Real UI screenshots for this README
│   └── servidor_actividad41_monolitico.cpp # Before-refactor reference
├── Doxyfile                          # Optional Doxygen HTML generation config
├── CHANGELOG.md                      # Activity history
├── Makefile
└── README.md
```

## 🧭 How to use

1. Start the server from the project root with `./servidor`.
2. Open `/login.html` and sign in with a user already stored in your database.
3. The administrator role can open `/admin.html` to search the directory and manage accounts. Do not test destructive actions on a real account; create and remove a temporary account instead.
4. An authenticated user can open `/archivos.html` to view and download files. Students can view and download but cannot upload. Teachers and administrators can upload permitted file types up to 10 MiB.
5. Select **Cerrar sesión** to invalidate the current session.

### Example API calls

The following examples use `curl` and the session cookie jar `cookies.txt`. They match the supplied screenshots, which show administrator account `admin_actividad39` and the uploaded file `Presentación.pdf`. Replace `YOUR_PASSWORD` locally with the account's password; do not write the password in this README or share it in a report.

**Sign in and save the session cookie:**

```bash
curl -i -c cookies.txt \
  -H 'Content-Type: application/json' \
  -d '{"usuario":"admin_actividad39","contrasena":"YOUR_PASSWORD"}' \
  http://localhost:8080/api/login
```

**Read the current profile:**

```bash
curl -i -b cookies.txt http://localhost:8080/api/perfil
```

Example successful body:

```json
{"ok":true,"usuario":"admin_actividad39","rol":"admin"}
```

**List users (administrator only):**

```bash
curl -i -b cookies.txt http://localhost:8080/api/usuarios
```

**Upload the demonstrated file (administrator or teacher):**

```bash
curl -i -b cookies.txt \
  -F 'archivo=@./Presentación.pdf' \
  http://localhost:8080/api/subir
```

The local file must be in the current directory (or use its full path). Running this command again uploads another copy; the screenshot shows the existing upload. A successful response identifies the file as `Presentación.pdf`, with MIME type `application/pdf` and uploader `admin_actividad39`.

**List shared files:**

```bash
curl -i -b cookies.txt http://localhost:8080/api/archivos
```

The response list should include `Presentación.pdf` uploaded by `admin_actividad39`.

## 🔌 API reference

All routes use the same origin, `http://localhost:8080`. Except for `POST /api/login`, API routes require the `sessionId` cookie. The server returns `401` for an absent/expired session and `403` when an authenticated role is not authorized. Role names are `admin`, `maestro`, and `alumno`; legacy value `administrador` is treated as `admin` by the router.

For JSON request bodies, send `Content-Type: application/json`. A `{usuario}` path parameter is the username; `{id}` is a positive numeric file ID. The table below reflects the current `Router.cpp` and `ControladorAPI.cpp` implementation.

| Method | Endpoint | Access | Request / behavior | Success |
|---|---|---|---|---|
| `POST` | `/api/login` | Public | JSON: `usuario`, `contrasena` | `200`; profile JSON and `Set-Cookie` |
| `POST` | `/api/logout` | Any signed-in role | No body required | `200 {"ok":true}`; expires the cookie |
| `GET` | `/api/perfil` | Any signed-in role | No body | `200` with `usuario` and `rol` |
| `GET` | `/api/usuarios` | `admin` | No body | `200` JSON array of users |
| `POST` | `/api/usuarios` | `admin` | JSON common user fields plus role-specific fields | `201` with created user; `409` if username exists |
| `GET` | `/api/usuarios/{usuario}` | `admin` | Username in path | `200` with one user; `404` if missing |
| `PUT` | `/api/usuarios/{usuario}` | `admin` | JSON user fields; path username must match body; blank password preserves current password | `200` with updated user |
| `DELETE` | `/api/usuarios/{usuario}` | `admin` | Username in path; cannot delete own account | `200 {"ok":true}` |
| `PUT` | `/api/usuarios/{usuario}/rol` | `admin` | JSON: `{"rol":"alumno"}`, `maestro`, or `admin`; cannot change own role | `200` with username and new role |
| `DELETE` | `/api/eliminarUsuario` | `admin` | JSON: `{"usuario":"name"}` | `200 {"ok":true}` |
| `GET` | `/api/menus` | `admin` | No body | `200` array with each account's polymorphic menu |
| `GET` | `/api/calificaciones` | `admin`, `maestro`, `alumno` | No body | `200`; demonstration response with an empty list |
| `POST` | `/api/calificaciones` | `admin`, `maestro` | No body required by this demo handler | `200`; authorization demonstration only, no grade persistence |
| `GET` | `/api/alumnos` | `admin`, `maestro` | No body; compatibility route currently lists user records | `200` JSON array |
| `POST` | `/api/alumnos` | `admin` | Same JSON create-user body as `/api/usuarios` | `201` with created user |
| `GET` | `/api/alumnos/{usuario}` | `admin`, `maestro` | Username in path | `200` with one user; `404` if missing |
| `PUT` | `/api/alumnos/{usuario}` | `admin` | Same update body rules as `/api/usuarios/{usuario}` | `200` with updated user |
| `DELETE` | `/api/alumnos/{usuario}` | `admin` | Username in path; cannot delete own account | `200 {"ok":true}` |
| `GET` | `/api/archivos` | Any signed-in role | No body | `200` array of stored-file metadata |
| `POST` | `/api/subir` | `admin`, `maestro` | `multipart/form-data`, file field name `archivo`; max 10 MiB | `201` with uploaded-file metadata |
| `GET` | `/archivo/{id}` | Any signed-in role | Positive numeric file ID | `200` file download |

The server also restricts static pages: `/login.html` is public, `/admin.html` requires an administrator, and `/archivos.html` requires any valid session. The `GET /api/calificaciones` and `POST /api/calificaciones` routes are didactic examples and do not store grades.

### Example user JSON

Common required fields are `nombre`, `usuario`, `contrasena`, and `rol`. Additional fields depend on the selected role:

```json
{
  "nombre": "Sample Student",
  "usuario": "sample_student",
  "contrasena": "replace-with-a-local-password",
  "rol": "alumno",
  "matricula": "S-001",
  "carrera": "Computer Science"
}
```

For teachers, optional role-specific fields are `especialidad` and `numeroEmpleado`; for administrators, the optional field is `departamento`. The server accepts the role values `alumno`, `maestro`, and `admin` when creating users.

### Common response codes

- `200` — successful request.
- `201` — user or file created.
- `400` — invalid route input or request body.
- `401` — missing, invalid, or expired session; or invalid login credentials.
- `403` — authenticated role is not permitted, or a protected self-change is rejected.
- `404` — endpoint, account, or file not found.
- `405` — method is not supported by the handler.
- `409` — duplicate username.
- `413` — request/file exceeds the configured limit.
- `415` — unsupported content type or file extension.
- `500` — internal persistence or server error.

## 🗃️ Data formats

### SQLite table: `usuarios`

The database file defaults to `data/sistema.db`. On startup, the server creates the `usuarios` table if missing and adds any supported role-specific columns that are absent.

| Column | SQLite type | Meaning |
|---|---|---|
| `usuario` | `TEXT PRIMARY KEY NOT NULL` | Unique login name |
| `nombre` | `TEXT NOT NULL` | Display name |
| `contrasena` | `TEXT NOT NULL` | Password as stored by this educational version |
| `rol` | `TEXT NOT NULL` | `alumno`, `maestro`, `admin` (legacy `administrador` is recognized by access checks) |
| `matricula` | `TEXT` | Student ID; used for students |
| `carrera` | `TEXT` | Student program; used for students |
| `especialidad` | `TEXT` | Teacher specialization |
| `numero_empleado` | `TEXT` | Teacher employee number |
| `departamento` | `TEXT` | Administrator department |

The JSON field `numeroEmpleado` maps to the SQLite column `numero_empleado`.

### Upload storage

Uploaded file bytes are stored under `data/uploads/`, not in `public/`. The server creates `data/uploads/index.txt` when it is absent. It contains one pipe-delimited row per file:

```text
id|nombreOriginal|nombreDisco|mime|tamano|fecha|usuario
```

Example (illustrative only):

```text
1|class-notes.pdf|1764950000_1_class-notes.pdf|application/pdf|24576|2026-12-05|teacher_user
```

The file ID is a positive integer. File extensions currently allowed are `.pdf`, `.png`, `.jpg`, `.jpeg`, `.gif`, `.txt`, `.csv`, `.doc`, `.docx`, `.xls`, `.xlsx`, `.ppt`, `.pptx`, and `.zip`. The maximum individual upload is 10 MiB. Preserve the index and files together when backing up or moving the project.

## 🧱 Architecture and code documentation

The modules communicate through references and small data types. `Servidor` owns the long-lived services and coordinates a request; `Router` evaluates the role/method permission; `ControladorAPI` handles endpoint behavior; persistence is delegated to `BaseDatosSQL` and `RepositorioArchivos`.

See [the architecture note](docs/architecture.md) for the request flow. Main public declarations in `include/` now use Doxygen-style blocks, including `@brief`, `@param`, and `@return` where appropriate.

### Optional: generate browsable HTML with Doxygen

Doxygen output is optional; the Markdown and code comments are useful without generating HTML. On Debian/Ubuntu/Mint, install Doxygen and run it from the project root:

```bash
sudo apt install doxygen
doxygen Doxyfile
```

The HTML site is generated under `docs/doxygen/html/`; open `docs/doxygen/html/index.html` in a browser. Generated files are not required to compile or run the server.

## ✅ Verification

- `make clean && make` builds the modular C++17 server with `-Wall -Wextra -Wpedantic`.
- The source tree, API table, database schema, and documentation paths were checked against the current project files.
- The login image is a clean application capture; the administrator directory and `Presentación.pdf` screenshots were supplied by the project owner from her local application. No database or credentials are part of the delivery.
- Earlier Activity 42 validation covered login/logout, CRUD, role restrictions, uploads/downloads, and persistence using temporary test data; Activity 43 documentation does not change runtime behavior.

## ⚠️ Known limitations and security

This is a local educational project, **not a production-ready service**. In particular:

- Passwords are compared as plain text in the existing database implementation. Do not use real or reused passwords.
- Sessions are stored in memory, so restarting the server invalidates them. The absolute session lifetime is 60 minutes and the inactivity timeout is 30 minutes.
- The sample server is intended for local HTTP; it does not configure HTTPS, a production firewall, or a public deployment.
- The API includes didactic routes for grades and menus; grades are not persisted.
- Back up `data/sistema.db` and all of `data/uploads/` before changing or moving the project.

A real deployment would require password hashing, HTTPS, stronger request handling and resource controls, secure secret management, backups, and security review.

## 👤 Author

**Kenia Mitzel Cazarez Torres** — student project documentation.

## 📄 License

No formal open-source license is included. This project is provided for **educational and academic use**; ask the author or instructor before redistributing it as an open-source package.

## 🙏 Acknowledgements

Created as part of the school project activities on C++ object-oriented programming, server development, persistence, and technical documentation. The Activity 41 monolithic implementation is retained under `docs/` as a comparison reference.

---

**Activity 43 · C++17 · SQLite · Documentation and Doxygen**
