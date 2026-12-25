# ScintiCore V1 — 3D-Printed Enclosure

> [!NOTE]
> **Coming Soon**
> 3D-printed case CAD files (`.step`, `.stl`, `.3mf`) and print settings for the pocket enclosure and detector head variants (`1× AFBR` and `9× MicroFC`) will be added to this directory in a future update.

## Mechanical Envelope Reference

All primary stack PCBs share a common mounting footprint for enclosure design:

| Parameter | Value |
| --- | --- |
| **Stack PCB Footprint** | `60.96 × 30.48 mm` (`2.4″ × 1.2″`) |
| **9× MicroFC Carrier Footprint** | `60.96 × 33.93 mm` (circular crystal boss overhang) |
| **1× AFBR Carrier Footprint** | `25.40 × 17.14 mm` |
| **Corner Mounting Holes** | 4× M3 plated/non-plated holes at corners |
| **External Openings Needed** | WIM USB-C port (left edge), OLED 1.3″ viewing window, tactile button (`SW2`), piezo sound vents, 4× pulse LED diffusers, optional DPU USB-C debug access |

## Planned Contents
- `cad/` — Parametric source / `.step` assembly models
- `stl/` — Print-ready `.stl` meshes (main shell, detector cap variants, button cap, light pipes)
- Recommended filament (matte opaque black PETG/ASA/PLA for light-tightness around the scintillator chamber) and print settings
