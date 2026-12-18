
"""Screwless OLED enclosure and compatible snap-fit tree base. Units are mm."""
from math import cos, radians, tan
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile
import importlib.util

from shapely.affinity import translate
from shapely.geometry import Polygon, box

ROOT = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("clock_dock", ROOT.parent/"petg-clock"/"build_clock_base.py")
dock = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dock)
tree = dock.tree
STL = ROOT/"stl"
ANGLE = 15
RAD = radians(ANGLE)
CENTER_Y = -34
RAMP_Z = 7.85
BOARD_X, BOARD_Y = 58, 31
POCKET_X, POCKET_Y = 59.8, 32.5
BOARD_SEAT = 6.3
HOOD_SEAM, HOOD_TOP = 6.8, 13.6
APERTURE = (-24.5,-10.5,4.0,5.5)
USB_HALF_WIDTH = 7.6
CLOCK_CLIP_X = 11
COVER_SEAM = 13


def body(width,depth,chamfer):
    return dock.chamfer(-width/2,-depth/2,width/2,depth/2,chamfer)


def prism(shape, bottom, top):
    return tree.solid(shape,top-bottom,bottom)


def separated(left,right):
    return (left ^ right).volume() < .025


def base_profile():
    return dock.shape_base().union(dock.chamfer(-38,-57,38,-12,4))


def clock_position(part):
    return part.rotate((ANGLE,0,0)).translate((0,CENTER_Y,RAMP_Z))


def radial_clip(profile,width,offset=0):
    """Extrude a radial/height section centered in the tangential direction."""
    return tree.solid(Polygon(profile),width).rotate((90,0,0)).translate((0,width/2+offset,0))


def base_tray(*, outline=None, with_board_rails=True):
    floor = base_profile() if outline is None else outline
    _, _, max_x, max_y = floor.bounds
    shell = floor.difference(floor.buffer(-1.85,join_style=2)).difference(
        box(-6.5,max_y-5,6.5,max_y+3))
    tray = prism(floor,0,2.4) + prism(shell,2.3,COVER_SEAM)
    clip = radial_clip([(42.0,2.25),(43.25,2.25),(43.25,16.0),(44.05,16.0),
                        (44.05,16.7),(43.25,18.2),(42.0,18.2)],8)
    clip = clip.translate((max_x-48,0,0))
    tray += clip + clip.rotate((0,0,180))
    # Two short open rails accept a small insulated MOSFET board or adhesive mount.
    if with_board_rails:
        for x in (-17,17):
            tray += prism(box(x-1,4,x+1,14),2.3,4.6)
    return tray


def base_cover_profile(*, outline=None, feed_points=None):
    outline = base_profile() if outline is None else outline
    side = outline.bounds[2]
    slots=box(side-6.37,-4.45,side-4.44,4.45).union(
        box(-side+4.44,-4.45,-side+6.37,4.45))
    if feed_points is None:
        feed_points=[(tree.FEED_R,0),(-tree.FEED_R,0),(0,tree.FEED_R),(0,-tree.FEED_R)]
    ports=tree.holes(feed_points,4.2)
    return outline.difference(dock.cross_slot()).difference(ports).difference(slots)


def cradle_floor():
    return body(66.0,37.0,2)


def cable_relief():
    return dock.chamfer(-20,-12,20,12,2)


def usb_cut():
    return prism(box(-37,-USB_HALF_WIDTH,-27,USB_HALF_WIDTH),3.2,12.2)


def cradle_clip():
    profile = [(16.95,1.35),(18.15,1.35),(18.15,8.45),(19.45,9.65),(19.45,10.15),
               (18.15,11.5),(16.95,11.5)]
    return radial_clip(profile,6).rotate((0,0,90)).translate((CLOCK_CLIP_X,0,0))


def board_cradle():
    out=cradle_floor()
    pocket=body(POCKET_X,POCKET_Y,1.25)
    wall=out.difference(pocket)
    for y in (-1,1):
        wall=wall.difference(box(CLOCK_CLIP_X-3.6,16.12,CLOCK_CLIP_X+3.6,19)
                             if y==1 else box(-CLOCK_CLIP_X-3.6,-19,-CLOCK_CLIP_X+3.6,-16.12))
    floor=prism(out.difference(cable_relief()),0,2)
    rim=prism(wall,1.9,7.55)
    ledges=prism(box(26.1,12.3,31.1,16.65),1.9,BOARD_SEAT)
    stops=prism(box(32.8,10.4,34.35,16.2),4.9,HOOD_SEAM)
    hooks=cradle_clip()
    return (floor + rim + ledges + ledges.rotate((0,0,180))
            + ledges.mirror((1,0,0)) + ledges.mirror((0,1,0))
            + stops + stops.rotate((0,0,180))
            + stops.mirror((1,0,0)) + stops.mirror((0,1,0))
            + hooks + hooks.rotate((0,0,180))) - usb_cut()


def hood():
    out=body(69.6,40.4,2.65)
    inside=body(66.7,37.7,2)
    view=dock.chamfer(*APERTURE,1.0)
    # With the roof on the bed, the two window bridges are only the latch width.
    sides=prism(out.difference(inside),HOOD_SEAM,HOOD_TOP-1.55)
    roof=prism(out.difference(view),HOOD_TOP-1.7,HOOD_TOP)
    press=prism(tree.disk(28.0,14.1,4.2),8.35,HOOD_TOP-1.55)
    clip_windows=prism(box(CLOCK_CLIP_X-3.55,18.2,CLOCK_CLIP_X+3.55,21),9.0,11.83)
    return (sides + roof + press + press.rotate((0,0,180))
            + press.mirror((1,0,0)) + press.mirror((0,1,0))
            - clip_windows - clip_windows.rotate((0,0,180)) - usb_cut())


def ramp():
    width, depth = 65.92, 36.92
    y0,y1=CENTER_Y-depth/2*cos(RAD),CENTER_Y+depth/2*cos(RAD)
    at=lambda y:RAMP_Z+(y-CENTER_Y)*tan(RAD)+.12
    profile=Polygon([(y0,2.82),(y1,2.82),(y1,at(y1)),(y0,at(y0))])
    shape=tree.solid(profile,width).rotate((90,0,90)).translate((-width/2,0,0))
    bounds=prism(dock.chamfer(-width/2,y0,width/2,y1,1.98),2.7,15)
    return shape ^ bounds


def cover(*, outline=None):
    tower=clock_position(board_cradle())
    wires=prism(dock.chamfer(-19.3,CENTER_Y-10,19.3,CENTER_Y+10,1.8),-.5,17)
    # Broad opening through the slope for downward header leads.
    front_feed = prism(tree.disk(0,-tree.FEED_R,4.2),-.5,19)
    return (prism(base_cover_profile(outline=outline),0,3)+ramp()+tower)-wires-front_feed


def validate(tray, cover_part, cap, cradle):
    existing_tree=[tree.put_upright(prism(shape,0,tree.PANEL_T),rot)
                   for shape,rot in zip(tree.make_tree(),(0,90))]
    hood_world=clock_position(cap).translate((0,0,COVER_SEAM))
    top=cover_part.translate((0,0,COVER_SEAM))
    pcb=prism(body(BOARD_X,BOARD_Y,.35),BOARD_SEAT,BOARD_SEAT+1.65)
    envelope=prism(box(-25,-11.5,25,11.5),BOARD_SEAT+1.55,BOARD_SEAT+4.2)
    pcb+=envelope
    assert separated(pcb,cap) and separated(pcb,cradle), "Nominal PCB interference"
    pcb_world=clock_position(pcb).translate((0,0,COVER_SEAM))
    parts=[tray,top,hood_world,pcb_world,*existing_tree]
    for i,item in enumerate(parts):
        for j,other in enumerate(parts[:i]):
            assert separated(item,other), (i,j,(item ^ other).volume())
    assert not separated(tray,top.translate((0,0,.5))), "Base latch misses the lid"
    assert not separated(cradle,cap.translate((0,0,.8))), "Hood latch misses the window lip"
    aperture_area=prism(box(-22,-8.2,1.5,3.1),10.3,14.0)
    plug=prism(box(-44,-6.6,-29,6.6),4.7,11.3)
    assert separated(cap,aperture_area)
    assert separated(cap,plug) and separated(cradle,plug)
    print("Assembly, latch engagement, display opening and nominal USB plug checked")


def main():
    STL.mkdir(exist_ok=True)
    bottom=base_tray()
    top=cover()
    cradle=board_cradle()
    cap=hood()
    validate(bottom,top,cap,cradle)
    options=[
        ("snap-base-tray",bottom),
        ("snap-base-lid-with-board-cradle",top),
        ("oled-usbc-snap-hood",cap.rotate((180,0,0))),
        ("test-board-cradle",cradle),
    ]
    tree.STL=STL
    files=[tree.export(name,part) for name,part in options]
    with ZipFile(ROOT/"stx-screwless-clock-base.zip","w",ZIP_DEFLATED) as z:
        for p in files + [ROOT/"装配说明.txt",ROOT/"无螺丝外壳预览.png"]:
            if p.exists():
                z.write(p,p.relative_to(ROOT))

if __name__=="__main__":
    main()

