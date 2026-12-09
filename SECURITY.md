# Security Policy

## Supported Versions

| Version | Supported |
| :--- | :--- |
| `main` (active development) | Yes |

## Reporting a Vulnerability

**Please do not report security vulnerabilities through public GitHub issues.**

Aegis Scheduler spawns operating-system processes (`fork`/`execvp`), handles signals (`SIGKILL`/`SIGTERM`), and parses state files. If you discover a security issue (such as command injection, privilege escalation, or unsafe file/process handling):

1. Report it privately using **GitHub Security Advisories** (`Security` -> `Advisories` -> `Report a vulnerability` on this repository).
2. Alternatively, contact the maintainer (`@Izpiz06`) privately at `mdizaan1192@gmail.com` or `izpizdev@gmail.com` with:
   * A clear description of the vulnerability and affected component
   * Steps to reproduce or a minimal proof of concept
   * Potential impact assessment

You can expect an acknowledgment within 72 hours and a coordinated remediation plan before public disclosure.
