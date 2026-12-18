
"""40 × 60 mm perfboard variant of the screwless OLED base (dimensions in mm)."""
import importlib.util
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

from shapely.geometry import box

ROOT = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("snap_case", ROOT.parent / "build_snap_case.py")
snap = importlib.util.module_from_spec(spec)
spec.loader.exec_module(snap)
prism = snap.prism

BOARD_WIDTH = 60.0
BOARD_DEPTH = 40.0
BOARD_THICKNESS = 1.6
BOARD_Y = 6.0
FLOOR_TOP = 2.4
BOARD_SEAT = 4.6
BOARD_TOP = BOARD_SEAT + BOARD_THICKNESS
HALF_W, HALF_D = BOARD_WIDTH / 2, BOARD_DEPTH / 2
FRONT, REAR = BOARD_Y - HALF_D, BOARD_Y + HALF_D
FRONT_BEAM_X0, FRONT_BEAM_X1 = -15.8, 4.58
RECESS_FLOOR = 1.8


def outline():
    return box(-35, -53, 35, 31).buffer(4, quad_segs=12)


def clock_wire_slot():
    return box(-7, -38.5, 7, -33.5).buffer(1, quad_segs=8)


def clock_recess():
    return snap.dock.chamfer(-24.6, -15.9, 24.6, 15.9, 2)


def rectangular_cover(plan):
    # The recess opens upward with a solid floor. The small slot is the
    # only wiring path through that floor to the lower compartment.
    deck = snap.base_cover_profile(outline=plan, feed_points=[(snap.tree.FEED_R, 0)])
    cover = prism(deck, 0, 3) + snap.ramp() + snap.clock_position(snap.board_cradle())
    recess = snap.clock_position(prism(clock_recess(), -15, 20))
    recess = recess ^ prism(box(-27, -60, 27, -12), RECESS_FLOOR, 31)
    return cover - recess - prism(clock_wire_slot(), -.2, 17)


def pcb_profile(width=BOARD_WIDTH, depth=BOARD_DEPTH):
    return box(-width / 2, BOARD_Y - depth / 2, width / 2, BOARD_Y + depth / 2)


def board_latch(front):
    # The lower slope prints without a shelf overhang; the upper slope is
    # the lead-in. Both stops overlap the edge of the seated PCB.
    tip_section = [(20.52, 2.3), (21.92, 2.3), (21.92, 8.25),
                   (20.70, 8.25), (19.38, 7.45), (19.38, 7.05),
                   (20.52, 6.34)]
    part = snap.radial_clip(tip_section, 4.4)
    if front:
        return part.rotate((0, 0, -90)).translate((2.6, BOARD_Y, 0))
    return part.rotate((0, 0, 90)).translate((0, BOARD_Y, 0))


def front_spring():
    beam = prism(box(FRONT_BEAM_X0, FRONT - 1.88, FRONT_BEAM_X1, FRONT - .56), 0, 6.16)
    return beam + board_latch(front=True)


def board_supports():
    # Four short pedestals contact only the PCB perimeter. Leave the
    # solder field open to the full 2.2 mm clearance below the board.
    supports = prism(box(25.7, REAR - 1.2, 29.45, REAR + 2.1), 2.3, BOARD_SEAT)
    supports += supports.mirror((1, 0, 0))
    supports += supports.mirror((0, 1, 0)).translate((0, 2 * BOARD_Y, 0))
    side = prism(box(HALF_W + .5, BOARD_Y - 4.0, HALF_W + 2.0, BOARD_Y + 4.0), 2.3, 6.3)
    rear_stop = prism(box(5.5, REAR + .53, 10.5, REAR + 1.9), 2.3, 6.2)
    return supports + side + side.mirror((1, 0, 0)) + rear_stop


def assembly_models():
    plan = outline()
    base = snap.base_tray(outline=plan, with_board_rails=False)
    # A U-shaped through relief is completed by the spring body. Its root
    # remains fused to the floor; the free end flexes along the tabletop.
    spring_relief = prism(box(-14.35, FRONT - 3.4, 6.5, FRONT + .8), -.2, FLOOR_TOP + .1)
    tray = (base - spring_relief) + front_spring() + board_latch(front=False) + board_supports()
    return tray, rectangular_cover(plan)


def validate(tray, cover):
    snap.validate(tray, cover, snap.hood(), snap.board_cradle())
    fitted = prism(pcb_profile(60.5, 40.5), BOARD_SEAT, BOARD_SEAT + 1.7)
    nominal = prism(pcb_profile(), BOARD_SEAT, BOARD_TOP)
    top = cover.translate((0, 0, snap.COVER_SEAM))
    assert snap.separated(fitted, tray) and snap.separated(fitted, top)
    assert not snap.separated(nominal.translate((0, 0, .95)), tray), "PCB retention is missing"
    component_zone = prism(box(-26, FRONT + 3, 26, REAR - 3), BOARD_TOP, BOARD_TOP + 6.3)
    solder_zone = prism(box(-25, FRONT + 2, 25, REAR - 2), BOARD_SEAT - 2.0, BOARD_SEAT)
    assert snap.separated(component_zone, top) and snap.separated(component_zone, tray)
    assert snap.separated(solder_zone, tray)
    assert outline().bounds == (-39.0, -57.0, 39.0, 35.0)
    floor_sample = prism(box(-21, -43, -11, -30), 0, RECESS_FLOOR)
    assert abs((floor_sample ^ cover).volume() - floor_sample.volume()) < .02
    assert snap.separated(prism(box(-6.5, -38.5, 6.5, -33.5), 0, 8), cover)
    # Bare pin envelopes for both long rows. Check up to 7.5 mm below PCB.
    pins = prism(box(-20, -14.7, 20, -12.2), snap.BOARD_SEAT - 7.5, snap.BOARD_SEAT)
    other_pins = pins.mirror((0, 1, 0))
    assert snap.separated(snap.clock_position(pins + other_pins), cover)
    lifted_hood = snap.clock_position(snap.hood().translate((0, 0, .8)))
    for edge in (box(-40, -60, 40, -43), box(-40, -25, 40, -12)):
        assert not snap.separated(lifted_hood ^ prism(edge, 0, 30), cover)
    print("40 x 60 board seats and retains; extra-stock and wire/solder envelope clear")


def main():
    stl = ROOT / "stl"
    stl.mkdir(exist_ok=True)
    tray, cover = assembly_models()
    validate(tray, cover)
    snap.tree.STL = stl
    files = [
        snap.tree.export("snap-tray-perfboard-40x60", tray),
        snap.tree.export("snap-lid-perfboard-40x60", cover),
    ]
    with ZipFile(ROOT / "stx-perfboard-40x60-base.zip", "w", ZIP_DEFLATED) as bundle:
        for p in files + [ROOT / "装配说明.txt", ROOT / "洞洞板卡座预览.png"]:
            if p.exists():
                bundle.write(p, p.relative_to(ROOT))


if __name__ == "__main__":
    main()

