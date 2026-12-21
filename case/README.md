# Case

Snap-fit case, OpenSCAD.

![Case: base and lid](image.png)

## Export STL

```
openscad -D 'part="base"' -o base.stl case.scad
openscad -D 'part="lid"' -o lid.stl case.scad
openscad -D 'part="light"' -o light.stl case.scad
```

| Part | Content | Material |
|---|---|---|
| base | bottom | any |
| lid | top | any |
| light | LED light pipes | transparent |

## Print

- Parts are exported in print orientation.
- `./make3mf.py` writes `lid.3mf`: lid and light pipes as one object, extruders 1 and 2.

## Assemble

1. Lay the lid upside down.
2. Insert the PCB, component side down, onto the pegs.
3. Snap on the base.
