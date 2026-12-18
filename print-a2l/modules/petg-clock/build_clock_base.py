
"""OLED dock for the cross-slot tree. Millimetres."""
from math import cos, radians, sin, tan
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile
import importlib.util

from shapely.affinity import translate
from shapely.geometry import LineString, Polygon, box

ROOT = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("tree_model", ROOT.parent/"petg-cross"/"build_models.py")
tree = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tree)
STL = ROOT/"stl"
TILT = 24
ANGLE = radians(TILT)
CENTER_Y = -33
RAMP_Z = 11.0
RAIL_X = 28
FRAME_THICK = 2.4
PCB_PITCH_X = 53
PCB_PITCH_Y = 25.4


def chamfer(x0,y0,x1,y1,c):
    return Polygon([(x0+c,y0),(x1-c,y0),(x1,y0+c),(x1,y1-c),
                    (x1-c,y1),(x0+c,y1),(x0,y1-c),(x0,y0+c)])


def shape_base():
    cross = translate(tree.outline("base-lower.dxf"),-48,-48)
    display_bay = chamfer(-37,-52,37,-19,4)
    return cross.union(display_bay)


def frame_profiles():
    margin = chamfer(-33,-18.5,33,18.5,2)
    opening = chamfer(-22,-15,22,15,2)
    board_slots = []
    for x in (-PCB_PITCH_X/2,PCB_PITCH_X/2):
        for y in (-PCB_PITCH_Y/2,PCB_PITCH_Y/2):
            board_slots.append(LineString([(x-1,y),(x+1,y)]).buffer(2))
    dock_holes = tree.holes([(-RAIL_X,0),(RAIL_X,0)],3.4)
    cut = margin.difference(opening).difference(dock_holes)
    for slot in board_slots:
        cut = cut.difference(slot)
    assert cut.is_valid and cut.geom_type=="Polygon"
    return cut,board_slots


def tray():
    outer = shape_base()
    interior = outer.buffer(-1.85,join_style=2)
    cable_exit = box(-6.5,43,6.5,51)
    walls = outer.difference(interior).difference(cable_exit)
    screws = tree.holes(tree.LID_POSTS,8).difference(tree.holes(tree.LID_POSTS,2.7))
    posts = tree.holes(tree.PCB_POSTS,6).difference(tree.holes(tree.PCB_POSTS,2.6))
    return (tree.solid(outer,2.4) + tree.solid(walls,10.6,2.4)
            + tree.solid(screws,10.6,2.4) + tree.solid(posts,2.6,2.4))


def cross_slot():
    hw = tree.JOINT_W/2
    return box(-11.3,-hw,11.3,hw).union(box(-hw,-11.3,hw,11.3))


def lid_profile():
    power = tree.holes([(0,tree.FEED_R),(tree.FEED_R,0),(-tree.FEED_R,0),(0,-tree.FEED_R)],4.2)
    wire_entry = chamfer(-13,-39,13,-30,1)
    return (shape_base().difference(cross_slot()).difference(power).difference(wire_entry)
            .difference(tree.holes(tree.LID_POSTS,3.4)))


def located(part):
    return part.rotate((TILT,0,0)).translate((0,CENTER_Y,RAMP_Z))


def clock_lid():
    lid = tree.solid(lid_profile(),3)
    # The ramp is printed on the lid. Two rails support only the frame edges.
    y0,y1 = CENTER_Y - 14.5,CENTER_Y + 14.3
    rail_profile=Polygon([(y0,2.8),(y1,2.8),
                          (y1,RAMP_Z+(y1-CENTER_Y)*tan(ANGLE)),
                          (y0,RAMP_Z+(y0-CENTER_Y)*tan(ANGLE))])
    for x in (-RAIL_X,RAIL_X):
        rail=tree.solid(rail_profile,7).rotate((90,0,90)).translate((x-3.5,0,0))
        pilot=located(tree.solid(tree.disk(x,0,2.7),6.5,-6))
        lid += rail - pilot
    return lid


def assembly_check(parts):
    base, cover, frame = parts
    frame = located(frame).translate((0,0,13))
    a,b=(tree.put_upright(tree.solid(shape,tree.PANEL_T),angle)
         for shape,angle in zip(tree.make_tree(),(0,90)))
    # PCB outline has room for a slightly larger sample. From the frame,
    # it sits on 6 mm spacers; the model includes a 3 mm upper clearance.
    pcb = located(tree.solid(box(-29.5,-16,29.5,16),4.6,FRAME_THICK+6)).translate((0,0,13))
    assembled = [base,cover.translate((0,0,13)),frame,a,b,pcb]
    for i,item in enumerate(assembled):
        for j,other in enumerate(assembled[:i]):
            assert (item ^ other).volume()<.02, (i,j,(item ^ other).volume())
    assert frame.bounding_box()[2] > 16 and pcb.bounding_box()[5] < 43
    print("Nominal board/carrier and existing tree pass assembly intersection check")


def main():
    STL.mkdir(exist_ok=True)
    frame,_=frame_profiles()
    parts=[tray(),clock_lid(),tree.solid(frame,FRAME_THICK)]
    assembly_check(parts)
    # Reuse the original export checks with a target local to this variant.
    tree.STL=STL
    files=[tree.export(name, part) for name,part in zip(
        ("clock-base-tray","clock-base-lid","oled-board-carrier"),parts)]
    with ZipFile(ROOT/"stx-oled-clock-base.zip","w",ZIP_DEFLATED) as z:
        for p in files + [ROOT/"装配说明.txt",ROOT/"时钟底座预览.png"]:
            if p.exists():
                z.write(p,p.relative_to(ROOT))

if __name__=="__main__":
    main()

