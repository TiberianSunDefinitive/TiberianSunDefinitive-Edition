---
key: Image
scope: aircrafttype
label: Image ID
see_also: [Voxel, Theater, NewTheater]
when_omitted:
  kind: computed
  note: Uses the ObjectType ID as the Image ID.
---

The value is both the basename of the artwork file and the name of the `art.ini` section the type's art settings are read from, so two types pointed at one Image ID share the entry as well as the file. Whether that basename is taken as a `.SHP` or as a `.VXL` is decided by [`Voxel=`](/keys/voxel/) in that section, and [`Theater=`](/keys/theater/#scope-aircrafttype) and [`NewTheater=`](/keys/newtheater/#scope-aircrafttype) are read from it as well. A shape that is not found leaves the type with no artwork rather than a substitute, and a vehicle without artwork is not drawn. Neither is a VoxelAnimType whose `.VXL` is missing or does not load.

The basename stands alone. One that carries a folder or a drive finds no file.
