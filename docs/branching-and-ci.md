# Branching, PR & CI Workflow

## Scope Policy

- **Liquid glass changes** (shader C/GLSL, Studio, playground, presets, liquid-glass docs, CI): committed on a feature branch, pushed, opened as a PR, verified by CI, and merged into `main`.
- **Keep branches**: do not pass `--delete-branch` when merging pull requests.
- **Local desktop tweaks & icons** (e.g. battery pill, dock magnification, GTK4 titlebar assets): kept local only and not pushed to the repo.

## Standard Flow

```bash
git checkout -b glass/<topic>
git add <liquid-glass files>
git commit -m "Describe change"
git push -u origin glass/<topic>
gh pr create --base main --head glass/<topic>
gh pr checks <num> --watch
gh pr merge <num> --merge
git checkout main && git pull origin main
```

## CI Checks (`.github/workflows/ci.yml`)

- `Static, Branding & Syntax Checks` — branding guard, JSON validation, Python `py_compile`, Node syntax checks for `extension.js` and HTML inline scripts.
- `Performance & Visual Consistency Guards` — baseline thresholds, `validate_presets.py`, and `shader_check.py`.
- `Ubuntu / GNOME Extension Build Safety` — full `meson setup --libdir=lib && ninja` when Mutter 50+ is present, or structure verification on older runners.
