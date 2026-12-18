
"""Build the two slotted PETG tree panels, the PCB base, and fit gauges."""
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

import json
from manifold3d import CrossSection, Error, Manifold, OpType
import numpy as np
from shapely.affinity import scale, translate
from shapely.geometry import LineString, Point, Polygon, box
from shapely.geometry.polygon import orient
from shapely.ops import unary_union
import trimesh

ROOT = Path(__file__).resolve().parent
OUTLINES = ROOT / "outlines.json"
STL = ROOT / "stl"
PANEL_T = 2.4
JOINT_W = 2.8
WIRE_W = .85
JOINT_Z = 118
PCB_POSTS = [(x, y) for x in (-19,19) for y in (-19,19)]
LID_POSTS = [(-40,0),(40,0)]
LEDGES = [(64,43),(55,100),(33.5,148)]  # radial center and bottom-edge height
PAIR_HALF = 5
FEED_R = 19.5


def outline(name):
    return Polygon(json.loads(OUTLINES.read_text())[name])


def section(shape):
    paths = []
    for poly in (shape,) if shape.geom_type == "Polygon" else shape.geoms:
        p = orient(poly, 1.0)
        paths += [np.asarray(p.exterior.coords[:-1])]
        paths += [np.asarray(r.coords[:-1]) for r in p.interiors]
    return CrossSection(paths)


def solid(shape, thickness, height=0):
    return section(shape).extrude(thickness).translate((0,0,height))


def disk(x, y, diameter):
    return Point(x,y).buffer(diameter/2, quad_segs=24)


def holes(positions, diameter):
    return unary_union([disk(x,y,diameter) for x,y in positions])


def wire_notch(x, y, direction, width):
    """Wire enters normal to the ledge and moves sideways into the round seat."""
    channel = LineString([(0,-1.5),(0,1.25),(.65,2.25),(1.35,2.25)]).buffer(width/2)
    seat = disk(1.35,2.25,1.3)
    lead_in = Polygon([(-.72,-.6),(.72,-.6),(width/2,.55),(-width/2,.55)])
    return translate(scale(channel.union(seat).union(lead_in),
                           xfact=direction, yfact=1, origin=(0,0)),x,y)


def canopy():
    side = translate(outline("fin-clear.dxf"),11,40).intersection(box(11,43,90,188))
    above = Polygon([(0,187),(21,187),(20,188),(4.5,218),(0,218)])
    body = unary_union([side, above, box(0,43,11.1,188)])
    body = body.union(scale(body,xfact=-1,yfact=1,origin=(0,0)))
    trunk = Polygon([(-11,13),(11,13),(11,16),(14,16),(14,43.1),
                      (-14,43.1),(-14,16),(-11,16)])
    return body.union(trunk)


def make_tree():
    body = canopy()
    star = outline("star.dxf")
    x0,_,x1,_ = star.bounds
    star = translate(star,-(x0+x1)/2,210)
    cuts = []
    for sign in (-1,1):
        for center, height in LEDGES:
            cuts.append(wire_notch(sign*(center-PAIR_HALF),height,-sign,WIRE_W))
            cuts.append(wire_notch(sign*(center+PAIR_HALF),height,sign,WIRE_W))
        for center in (23,39):
            cuts.append(wire_notch(sign*center,43,sign,WIRE_W))
    rail = body.difference(unary_union(cuts))
    half = JOINT_W/2
    a = rail.difference(box(-half,JOINT_Z-.2,half,250))
    b = rail.union(star).difference(box(-half,5,half,JOINT_Z+.2))
    assert a.is_valid and b.is_valid and a.geom_type == b.geom_type == "Polygon"
    assert a.bounds == (-85.0,13.0,85.0,218.0)
    assert b.bounds == (-85.0,13.0,85.0,243.0)
    return a,b


def base():
    outer = translate(outline("base-lower.dxf"),-48,-48)
    cavity = outer.buffer(-1.85,join_style=2)
    cable_exit = box(-6.5,-51,6.5,-43)
    ring = outer.difference(cavity).difference(cable_exit)
    screw_pillars = holes(LID_POSTS,8).difference(holes(LID_POSTS,2.7))
    pcb_pillars = holes(PCB_POSTS,6).difference(holes(PCB_POSTS,2.6))
    tray = (solid(outer,2.4) + solid(ring,10.6,2.4)
            + solid(screw_pillars,10.6,2.4) + solid(pcb_pillars,2.6,2.4))
    cross = box(-11.3,-JOINT_W/2,11.3,JOINT_W/2)
    cross = cross.union(box(-JOINT_W/2,-11.3,JOINT_W/2,11.3))
    guides = holes([(FEED_R,0),(-FEED_R,0),(0,FEED_R),(0,-FEED_R)],4.2)
    lid_profile = outer.difference(cross.union(guides).union(holes(LID_POSTS,3.4)))
    return tray,solid(lid_profile,3),lid_profile


def tests():
    wire = box(0,0,40,14)
    for i,width in enumerate((.65,WIRE_W,1.05)):
        wire = wire.difference(wire_notch(8+12*i,0,1,width))
    gauge = box(0,0,40,15)
    for i,width in enumerate((2.65,JOINT_W,2.95)):
        x = 8+12*i
        gauge = gauge.difference(box(x-width/2,-1,x+width/2,7))
    key = box(0,0,16,12)
    return solid(wire,PANEL_T),solid(gauge,PANEL_T),solid(key,PANEL_T)


def put_upright(part, angle):
    return part.rotate((90,0,0)).translate((0,PANEL_T/2,0)).rotate((0,0,angle))


def export(name, part):
    assert part.status() == Error.NoError and len(part.decompose()) == 1, name
    m = part.to_mesh()
    mesh = trimesh.Trimesh(m.vert_properties[:,:3],m.tri_verts)
    mesh.apply_translation(-mesh.bounds[0])
    assert mesh.is_volume and mesh.is_watertight
    path = STL / f"{name}.stl"
    mesh.export(path)
    output = trimesh.load(path,force="mesh")
    assert output.is_watertight and output.is_volume
    assert np.allclose(output.extents,mesh.extents)
    assert np.all(output.extents < [330,320,325])
    print(name, np.round(output.extents,2))
    return path


def main():
    STL.mkdir(exist_ok=True)
    shape_a,shape_b = make_tree()
    a,b = [solid(p,PANEL_T) for p in (shape_a,shape_b)]
    tray,lid,_ = base()
    mesh = [tray,lid.translate((0,0,13)),put_upright(a,0),put_upright(b,90)]
    for i,part in enumerate(mesh):
        for other in mesh[:i]:
            assert (other ^ part).volume() < .01
    bounds = Manifold.batch_boolean(mesh,OpType.Add).bounding_box()
    assert np.allclose(bounds,(-85,-85,0,85,85,243),atol=.01)
    # Each notch has a channel from the exterior and keeps its round seat clear.
    for profile in (shape_a,shape_b):
        for sign in (-1,1):
            for center,height in LEDGES:
                for delta in (-1,1):
                    at = sign * (center + delta * PAIR_HALF)
                    direction = sign * delta
                    assert not profile.intersects(Point(at+1.35*direction,height+2.25))
                    assert not profile.intersects(LineString([(at,height-.2),(at,height+1.25)]))
    items = [("tree-a-top-slot",a),("tree-b-bottom-slot-star",b),("pcb-base-tray",tray),("pcb-base-lid",lid)]
    items += list(zip(("test-wire-065-085-105","test-interlock-265-280-295","test-interlock-key"),tests()))
    paths = [export(name,part) for name,part in items]
    with ZipFile(ROOT/"stx-cross-petg-pack.zip","w",ZIP_DEFLATED) as archive:
        for file in paths + [ROOT/"走线与装配.txt",ROOT/"走线与装配.png"]:
            if file.exists():
                archive.write(file,file.relative_to(ROOT))
    print("243 mm assembled, intersection check passed")


if __name__ == "__main__":
    main()

