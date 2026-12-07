# Changelog

All notable changes to this project are recorded here. This file follows the structure of [Keep a Changelog](https://keepachangelog.com/).

## [Activity 43] - 2026-12-05

### Added
- Complete English README with installation, build/run instructions, project structure, usage examples, API reference, data formats, author, and license note.
- A clean login-page capture and initial local application screenshots.
- Doxygen documentation for the principal classes and public interfaces.
- `docs/architecture.md` with a Mermaid module and request-flow diagram.
- `Doxyfile` for optional HTML documentation generation.

### Unchanged
- Runtime behavior, routes, role rules, SQLite schema, frontend, and file-storage format from Activity 42.

### Data note
- The temporary screenshot database and demo upload were removed from the deliverable. The user's local `data/sistema.db` and `data/uploads/` files must be preserved separately.


## [Screenshot and example update] - 2026-12-06

### Updated
- Replaced the administrator-directory and file-library demo images with complete screenshots supplied by the project owner; both are cropped to exclude browser chrome and the desktop.
- Aligned the login example with `admin_actividad39` and the upload/list examples with `Presentación.pdf`.
- Kept passwords and session cookies out of the README and package.
