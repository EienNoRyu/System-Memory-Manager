# Security Policy

## Privilege Model
System Memory Manager provides an explicit 3-stage privilege slider (**Standard User** -> **Administrator** -> **TrustedInstaller + SYSTEM**) and an opt-in **IP (Inherit Privileges)** toggle for process restarts (OFF by default, safely relaunching restarted apps as Standard User unless explicitly enabled).

## Reporting a Vulnerability
If you discover a privilege escalation issue, handle leak, or crash bug:
- Please open a private security advisory on GitHub or report it via Issues without posting sensitive host tokens or private dumps.
- Never commit `config.ini`, `system_memory_manager.log`, or OAuth/PAT JSON files to any repository.
