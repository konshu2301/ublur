# uBlur Studio Shortcuts & Workflow

Reference for `tools/liquid-glass-studio.html` (uBlur Liquid Glass Studio v1.0).

## Keyboard Shortcuts

| Action | Shortcut |
| --- | --- |
| Rename selected layer | `F2` (or double-click layer row) |
| Save local checkpoint | `Ctrl/Cmd + S` |
| Export project `.zip` | `Ctrl/Cmd + Shift + S` |
| Open project / checkpoint | `Ctrl/Cmd + O` |
| Group selected layers | `Ctrl/Cmd + G` |
| Ungroup selected group | `Ctrl/Cmd + Shift + G` |
| Undo / Redo | `Ctrl/Cmd + Z`, `Ctrl/Cmd + Shift + Z` / `Y` |
| Select all / Duplicate / Copy / Paste | `Ctrl/Cmd + A`, `D`, `C`, `V` |
| Delete selection | `Delete` / `Backspace` |
| Nudge (`1px` / `10px`) | `Arrow keys` / `Shift + Arrow keys` |
| Z-order down / up (to back / front) | `[` / `]` (`+ Ctrl/Cmd`) |
| Fit / 100% zoom | `Shift + 1` / `Shift + 0` |
| Zoom in / out | `+` / `-` |

## Selection, Guides & Export

- **Smart guides**: `#f24822` alignment lines and `×` cross markers snap within `6px / view.zoom` (hold `Alt` to disable).
- **Checkpoints**: saved locally in `localStorage` (`ublur_checkpoints_v1`, max 15).
- **Multi-select ZIP export**: combines selected layers into a single union-bounds `<slug>.png` + `<slug>.json` (`type: "ublur-combined-group"`).
- **Import Set**: appends a new layer with a fresh `id` without overwriting the active layer.
