# Excavator terrain levelling (removed)

The excavator (`GEXC` GDI Excavator, `NEXC` Nod Excavator) is removed. Its code, rules and text went
in 0.2.22; its four model files, its credit line and its announcer line followed on the user's word
"Excavator can be cleared" (2026-11-20). Its levelling moved to pavement, which levels its own ground
at once and can be painted over an area: see `pavement.md`. That document lists what was removed,
where the backups are, and how older saves and maps load.

The excavator levelled a 4x4 area one corner step at a time after a deploy order, five jobs per
vehicle, from 0.2.0 until it was parked (`TechLevel=-1`) on 2026-11-20 and then removed. The release
records `OpenTS-src/manual/changes/excavator-terrain-levelling.md` and `excavator-buildable.md`
describe that version.
