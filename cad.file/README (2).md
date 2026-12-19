# CAD: CMC Motor Monitor enclosure and PCB model

3D files for the ElectroZen CMC Motor Monitor. Part of the Hardware Hackathon 4.0 repository: see the [main README](../README.md) for the project overview, firmware and PCB.

![Enclosure assembly preview](enclosure/print_files/EZ_assembly_preview.png)

## Folder layout

```
cad/
├── README.md
├── KCT_HACK.step                     PCB 3D model exported from Altium
└── enclosure/
    ├── print_files/                  FINAL print set
    │   ├── EZ_base.stl               Base housing
    │   ├── EZ_top.stl                Top lid
    │   ├── EZ_assembly.step          Base + lid assembly
    │   ├── EZ_assembly_preview.png   Render of the assembly
    │   └── EZ_print_notes.txt        Printing recommendations
    ├── *.step, *.stl                 Earlier revisions (RevA, RevD, RevE, Compact, 20mm, 72mm, InPlace)
    └── release_manifest.json         Manifest of the RevA enclosure-with-PCB STEP
```

## Which files to use

| Purpose | File |
| --- | --- |
| Print the enclosure | `enclosure/print_files/EZ_base.stl` and `EZ_top.stl` |
| View or edit the assembly | `enclosure/print_files/EZ_assembly.step` |
| Check PCB fit | `KCT_HACK.step` (PCB model) |

The files in `print_files/` are the latest set. The other STEP and STL files in `enclosure/` are earlier design iterations kept for history. `release_manifest.json` describes `KCT_HACK_Enclosure_With_PCB_RevA.step`, an early revision (110 x 76 mm plate), not the final enclosure.

## Design summary

- Two parts: a base housing and a top lid with a 1.0 mm recessed seat for the 16-LED ring (OD 70.4 mm, ID 49.6 mm) and a 20.4 x 25.4 mm display seat.
- "ElectroZen" lettering embossed 0.5 mm on the outer face of the lid.
- Base has a 16 x 5 mm rectangular side port (U3) and a 10 mm round hole on the short end.
- Lid is held by friction-fit alignment lips with 0.20 mm clearance, with ribs that hold the PCB down. No snap hooks.
- Closed height is 22.00 mm (22.50 mm including the embossed lettering). Side walls are 1.5 mm (U3 side) and 2.0 mm (other three sides). Minimum wall under the recesses is 1.0 mm.
- Both STLs are binary, in millimetres, watertight single solids.

## Printing

| Setting | Value |
| --- | --- |
| Material | PETG preferred. PLA+ acceptable for indoor prototypes |
| Nozzle | 0.4 mm |
| Bed / nozzle | PETG 75 to 80 C / 235 to 245 C. PLA+ 60 C / 205 to 215 C |
| Layer height | 0.20 mm (0.16 mm optional) |
| Walls | 3 (1.2 mm perimeter) |
| Top / bottom layers | 5 / 5 |
| Infill | 15 to 20 percent Gyroid or Grid |
| Elephant foot compensation | 0.15 to 0.20 mm |

- **Base:** floor on the build plate, opening upward. No supports. Brim is optional (4 mm on smooth PEI).
- **Lid:** outer face down. Use supports or a 2-layer raft under the outer face because of the embossed lettering. Light tree or touching-build-plate supports keep the 1.0 mm recess steps crisp.
- **Estimate (PETG):** base about 32 g and 1 h 35 min to 2 h. Lid about 18 g and 55 min to 1 h 15 min. Total about 50 g and 2.5 to 3.25 hours.

## Assembly notes

1. Print both parts and clean any support marks from the lid recesses.
2. Fit the PCB into the base so the U3 port and the 10 mm hole line up with the cables.
3. Seat the LED ring and the OLED in the lid recesses.
4. Press the lid onto the base lips. Keep a vent opening near the buck converter if you change the design.

## Tools

The enclosure was modelled with Autodesk Fusion and exported as neutral STEP. The PCB model comes from the Altium project in `pcb/altium/KCT_HACK/`.
