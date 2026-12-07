# Architecture and request flow

The application is a small educational server. The modules communicate through C++ interfaces and references; the public frontend is served as static content by the same server process.

## Module diagram

```mermaid
flowchart LR
    Browser[Browser<br/>HTML · CSS · JavaScript] -->|TCP / HTTP| Server[Servidor]
    Server -->|static pages| Public[public/]
    Server -->|API request| Controller[ControladorAPI]
    Controller -->|role + method| Router[Router]
    Controller -->|users| Database[BaseDatosSQL]
    Controller -->|file metadata / bytes| Files[RepositorioArchivos]
    Server --> Sessions[GestorSesiones]
    Controller --> Sessions
    Database --> SQLite[(data/sistema.db)]
    Files --> Uploads[(data/uploads/ and index.txt)]
    Controller --> Domain[Usuario / Alumno / Maestro / Administrador]
```

## Request flow

```mermaid
sequenceDiagram
    participant B as Browser / client
    participant S as Servidor
    participant G as GestorSesiones
    participant R as Router
    participant C as ControladorAPI
    participant D as BaseDatosSQL / RepositorioArchivos

    B->>S: TCP connection + HTTP request
    S->>S: Read method, path, headers, and body
    alt Static page request
        S->>G: Validate cookie when page is protected
        S-->>B: Static file or 401/403/404 response
    else API request
        S->>C: Delegate route, method, body, and request
        alt Login
            C->>D: Find account and compare credentials
            C->>G: Create in-memory session
            C-->>B: JSON response + HttpOnly cookie
        else Authenticated API request
            C->>G: Validate and refresh session
            C->>R: Check method and role
            R-->>C: Allow or deny
            C->>D: Perform requested persistence operation
            C-->>B: JSON or download response
        end
    end
```

## Responsibilities

| Module | Responsibility |
|---|---|
| `Servidor` | Owns the listening socket and long-lived services; accepts a connection, reads a request, applies static-page protection, and delegates API requests. |
| `ControladorAPI` | Implements authentication, route handlers, account operations, file listing/upload/download responses, and role checks through `Router`. |
| `Router` | Maps method/path combinations to permitted roles and denies unlisted combinations. |
| `HTTP` | Provides request parsing, JSON helpers, multipart handling, MIME lookup, path checks, and HTTP response serialization. |
| `Usuario` hierarchy | Holds shared account data and role-specific fields; derived classes provide polymorphic menus and JSON output. |
| `BaseDatosSQL` | Creates/compatibly extends the `usuarios` table and performs parameterized SQLite CRUD queries. |
| `GestorSesiones` | Creates random session IDs, checks absolute/inactivity expiry, refreshes activity, and invalidates sessions. |
| `RepositorioArchivos` | Stores uploaded bytes privately and persists metadata in a pipe-delimited index. |

## Important boundaries

- `public/` contains browser assets; uploaded files are kept in `data/uploads/` so they are not served as public static assets.
- SQLite stores users, not uploaded-file bytes.
- Session data is in memory and is lost when the server process stops.
- The architecture diagram describes the existing educational implementation; it is not a production deployment topology.
