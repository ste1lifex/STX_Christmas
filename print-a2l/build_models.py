"""Generate and check the diagonal tree base for the measured HW-364A. Millimetres."""

from math import sqrt
from pathlib import Path
import runpy

from manifold3d import Manifold, OpType
from shapely.affinity import rotate
from shapely.geometry import LineString, MultiPoint, Polygon, box


HERE = Path(__file__).resolve().parent
ARCHIVE = HERE / "modules"
LEGACY = ARCHIVE / "petg-clock-snap" / "perfboard-40x60"
perf = runpy.run_path(str(LEGACY / "build_perfboard_base.py"))
snap = perf["snap"]
tree = snap.tree
prism = snap.prism

TREE_ANGLE = 45
FEED_X = tree.FEED_R / sqrt(2)
SOCKET_WIDTH = 2.64
SOCKET_TOP = 10.6
DIFFUSER_THICKNESS = .8
FRAME_THICKNESS = 1.6
RIM_WIDTH = 2.8
BOARD_WIDTH, BOARD_DEPTH, PCB_THICKNESS = 59.3, 31.0, 1.6
POCKET_WIDTH, POCKET_DEPTH = 60.0, 31.6
PCB_SEAT = snap.BOARD_SEAT
PCB_TOP = PCB_SEAT + PCB_THICKNESS
DECK_THICKNESS = 2.96
DECK_EXTRA = 2.2
LID_POSITION = snap.COVER_SEAM + DECK_EXTRA
SCREW_LENGTH = 6.0
SCREW_HEAD = 3.5
SCREW_CLEARANCE = 2.45
PILOT_DIAMETER = 1.7
PILOT_DEPTH = 4.5
BASE_FIXINGS = ((-33.8, -46.5), (33.8, -46.5), (-34, 28.5), (34, 28.5))
BASE_SCREW_SEAT = snap.COVER_SEAM - 2.7
BASE_DRIVER_WELL = 4.6
BASE_WELL_NECK = 3.75
# Hole centres rectified from the photograph and measured PCB outline.
# Keep the USB end on the left and the FLASH key toward the front.
BOARD_FIXINGS = ((-27.1, 12.95), (-26.85, -12.45), (27.0, 13.1), (27.1, -13.0))
HOOD_SCREW_SEAT = 9.1
DRIVER_WELL = 4.6
# The glass dimensions were measured. Screen and switch offsets were estimated
# from the calibrated front photo, in the board plane with USB-C on the left.
OLED_CENTER = (-10.0, -2.3)
OLED_WINDOW = (OLED_CENTER[0] - 12, OLED_CENTER[1] - 7,
               OLED_CENTER[0] + 12, OLED_CENTER[1] + 7)
FLASH_CENTER = (-26.7, -6.8)
FLASH_TIP_Z = 10.5
ROOF_TOP = snap.HOOD_TOP
ROOF_BOTTOM = ROOF_TOP - 1.7


def holes_at(centres, diameter, bottom, top):
    return prism(tree.holes(centres, diameter), bottom, top)


def tap_holes(centres, surface):
    pilot = holes_at(centres, PILOT_DIAMETER, surface - PILOT_DEPTH, surface + .2)
    entry = holes_at(centres, 2.05, surface - .4, surface + .2)
    return pilot + entry


def tray():
    original, _ = perf["assembly_models"]()
    # The hollow posts put the screw seats near the seam so a 6 mm screw
    # reaches the lid. They open through the bottom for the head and driver.
    hook_trim = prism(box(32.9, -4.2, 36.3, 4.2), 2.399, 19)
    shell = original - hook_trim - hook_trim.rotate((0, 0, 180))
    post_section = tree.holes(BASE_FIXINGS, 7.8).intersection(perf["outline"]())
    posts = prism(post_section, 2.35, snap.COVER_SEAM)
    well_radius, neck_radius, shank_radius = BASE_DRIVER_WELL / 2, BASE_WELL_NECK / 2, SCREW_CLEARANCE / 2
    profile = Polygon([(0, -.2), (well_radius, -.2), (well_radius, BASE_SCREW_SEAT - .7),
                       (neck_radius, BASE_SCREW_SEAT - .05), (neck_radius, BASE_SCREW_SEAT),
                       (shank_radius, BASE_SCREW_SEAT), (shank_radius, snap.COVER_SEAM + .2),
                       (0, snap.COVER_SEAM + .2)])
    bore = Manifold.revolve(tree.section(profile), 96)
    bores = Manifold.batch_boolean([bore.translate((x, y, 0)) for x, y in BASE_FIXINGS], OpType.Add)
    return shell + posts - bores


def header_opening():
    # The narrow ends leave space for four screw posts. The middle is wider than
    # the PCB so the two peripheral rows can accept full-width housings.
    return box(-30.0, -11.5, 30.0, 11.5).union(box(-25.6, -16.7, 25.6, 16.7))


def cradle():
    outside = snap.cradle_floor()
    pocket = snap.body(POCKET_WIDTH, POCKET_DEPTH, .6)
    rim = outside.difference(pocket)
    # Taper each post into the existing corner ledge. A full-diameter
    # bottom on this inclined carrier would leave an unsupported shelf.
    ledge = prism(box(25.5, 11.05, 31, 16.75), 1.9, PCB_SEAT)
    ledges = ledge + ledge.mirror((1, 0, 0)) + ledge.mirror((0, 1, 0)) + ledge.rotate((0, 0, 180))
    foot = Manifold.cylinder(3.4, 1.48, 2.8, 48).translate((0, 0, 1.88))
    shoulder = Manifold.cylinder(PCB_SEAT - 5.25, 2.8, circular_segments=48).translate((0, 0, 5.25))
    shaped_post = foot + shoulder
    posts = Manifold.batch_boolean([shaped_post.translate((x, y, 0)) for x, y in BOARD_FIXINGS],
                                   OpType.Add)
    floor = prism(outside.difference(header_opening()), 0, 2)
    guides = prism(rim, 1.9, 7.55) - prism(header_opening(), 0, PCB_SEAT)
    return floor + guides + ledges + posts - snap.usb_cut() - tap_holes(BOARD_FIXINGS, PCB_SEAT)


def flash_slit():
    x, y = FLASH_CENTER
    # Root the tongue behind the key to clear the front-left screw well.
    return LineString([(x - 2.5, 6.0), (x - 2.5, y - 1.9),
                       (x + 2.5, y - 1.9), (x + 2.5, 6.0)]).buffer(.46)


def hood():
    outside = snap.body(69.6, 40.4, 2.65)
    inside = snap.body(66.7, 37.7, 2)
    view = snap.dock.chamfer(*OLED_WINDOW, .7)
    sides = prism(outside.difference(inside), snap.HOOD_SEAM, ROOF_TOP - 1.55)
    roof = prism(outside.difference(view).difference(flash_slit()), ROOF_BOTTOM, ROOF_TOP)
    clamp = holes_at(BOARD_FIXINGS, 6.0, PCB_TOP, ROOF_TOP - 1.55)
    screw_clearance = holes_at(BOARD_FIXINGS, SCREW_CLEARANCE, PCB_TOP - .2, ROOF_TOP + .2)
    screw_well = holes_at(BOARD_FIXINGS, DRIVER_WELL, HOOD_SCREW_SEAT, ROOF_TOP + .2)
    # A shallow dot makes the externally pressable area identifiable.
    mark = prism(tree.disk(*FLASH_CENTER, 2.5), ROOF_TOP - .38, ROOF_TOP + .2)
    plunger = prism(tree.disk(*FLASH_CENTER, 2.8), FLASH_TIP_Z, ROOF_BOTTOM + .2)
    return sides + roof + clamp + plunger - mark - screw_clearance - screw_well - snap.usb_cut()


def cross_profile(half_length, width):
    half_width = width / 2
    arm = box(-half_length, -half_width, half_length, half_width)
    return arm.union(rotate(arm, 90, origin=(0, 0)))


def tree_socket():
    # The upper step surrounds the wider trunk above its 3 mm foot.
    outer = cross_profile(16.45, 9.0).buffer(.45).buffer(-.45)
    base_slot = prism(cross_profile(11.32, SOCKET_WIDTH), -DECK_EXTRA - .2, 3)
    upper_slot = prism(cross_profile(14.36, SOCKET_WIDTH), 2.93, SOCKET_TOP + .2)
    entry = prism(cross_profile(14.55, 3.0), SOCKET_TOP - .55, SOCKET_TOP + .2)
    socket = prism(outer, 2.8, SOCKET_TOP) - upper_slot - entry

    # A pair of elastic fingers on each wing grip the tree panel without
    # forcing the slot closed along its entire length.
    spring_gap = LineString([(6.6, 1.05), (6.6, 3.0),
                             (12.3, 3.0), (12.3, 1.05)]).buffer(.43)
    relief = prism(spring_gap, 4.6, SOCKET_TOP + .2)
    relief += relief.mirror((0, 1, 0))
    nib_profile = Polygon([(1.46, 6.1), (1.15, 8.05), (1.15, 9.3), (1.46, 10.0)])
    nib = tree.solid(nib_profile, 2.1).rotate((90, 0, 90)).translate((8.4, 0, 0))
    nib += nib.mirror((0, 1, 0))
    fingers = nib + nib.rotate((0, 0, 90)) + nib.rotate((0, 0, 180)) + nib.rotate((0, 0, 270))
    for angle in (0, 90, 180, 270):
        socket -= relief.rotate((0, 0, angle))
    return [part.rotate((0, 0, TREE_ANGLE)) for part in (socket, base_slot, fingers)]


def lid(board_cradle):
    deck = perf["outline"]().difference(tree.disk(FEED_X, FEED_X, 4.2))
    ramp_relief = snap.clock_position(prism(header_opening(), -15, 3.0))
    ramp_relief = ramp_relief ^ prism(box(-33, -58, 33, -12), -DECK_EXTRA - .2, 31)
    # Continue the back of the ramp to the deck. Its inner face follows
    # the angled wire passage, so the rear wall has a continuous footing.
    heel_profile = Polygon([(-16.2, 2.8), (-13.55, 2.8),
                            (-16.55, 14.15), (-18.65, 14.15)])
    heel = tree.solid(heel_profile, 55).rotate((90, 0, 90)).translate((-27.5, 0, 0))
    socket, base_slot, fingers = tree_socket()
    blind_pilots = tap_holes(BASE_FIXINGS, DECK_EXTRA).mirror((0, 0, 1))
    return (prism(deck, -DECK_EXTRA, DECK_THICKNESS) + snap.ramp() + heel - ramp_relief
            + snap.clock_position(board_cradle) + socket + fingers - base_slot - blind_pilots)


def tree_profiles():
    top_slot, bottom_slot = tree.make_tree()
    crown = Polygon([(0, 243), (3.6, 232), (14, 228), (3.6, 224), (0, 213),
                     (-3.6, 224), (-14, 228), (-3.6, 232)])
    crown = crown.difference(crown.buffer(-2.15))
    lower_body = bottom_slot.intersection(tree.canopy())
    return top_slot, lower_body.union(crown)


def panel_regions(profile):
    spine = box(-4.8, 34, 4.8, 218)
    catches = [(sign * (center + shift), height + 1.3)
               for sign in (-1, 1) for center, height in tree.LEDGES
               for shift in (-tree.PAIR_HALF, tree.PAIR_HALF)]
    catches += [(sign * radius, 44.3) for sign in (-1, 1) for radius in (23, 39)]
    pads = MultiPoint(catches).buffer(4.0)
    lands = box(-16, 12, 16, 42).union(spine).union(pads)
    membrane = (profile.buffer(-RIM_WIDTH).difference(lands.buffer(.18))
                .intersection(box(-90, 42, 90, 218)))
    return lands, membrane


def tree_panels():
    panels = []
    for profile in tree_profiles():
        lands, field = panel_regions(profile)
        outside_lands = box(-90, 8, 90, 250).difference(lands)
        above_field = prism(field, DIFFUSER_THICKNESS, tree.PANEL_T + .2)
        panel = (prism(profile, 0, tree.PANEL_T)
                 - prism(outside_lands, FRAME_THICKNESS, tree.PANEL_T + .2)
                 - above_field)

        assert panel.volume() < .7 * profile.area * tree.PANEL_T
        foot = prism(profile.intersection(box(-15, 12, 15, 40)), 0, tree.PANEL_T)
        assert (foot - panel).volume() < .025, "Tree socket contact must stay full thickness"
        assert (prism(profile, 0, DIFFUSER_THICKNESS) - panel).volume() < .025
        assert snap.separated(panel, above_field), "Each wing must have a flat 0.8 mm face"
        panels.append(panel)
    return panels


def validate_fasteners(centres, clamp, posts, seat, surface, driver_diameter):
    tip = seat - SCREW_LENGTH
    engagement = surface - tip
    assert 2.9 < engagement < PILOT_DEPTH - 1.0
    for centre in centres:
        hole = (centre,)
        core = holes_at(hole, PILOT_DIAMETER - .1, tip, surface)
        shaft = holes_at(hole, 2.0, surface, seat)
        driver = holes_at(hole, driver_diameter, seat, seat + 12)
        head = holes_at(hole, SCREW_HEAD, seat - .25, seat)
        thread = holes_at(hole, 2.0, tip, surface - .4)
        stop = holes_at(hole, PILOT_DIAMETER - .1, surface - PILOT_DEPTH - .3,
                        surface - PILOT_DEPTH - .05)
        assert snap.separated(clamp, core + shaft + driver), centre
        assert snap.separated(posts, core + shaft + driver), centre
        assert (head ^ clamp).volume() > 1.1, centre
        assert (thread ^ posts).volume() > 1.7, centre
        assert (stop ^ posts).volume() > .2, centre


def validate(bottom, top, cap, board_cradle, panels):
    assert perf["outline"]().bounds == (-39.0, -57.0, 39.0, 35.0)
    board = prism(snap.body(BOARD_WIDTH, BOARD_DEPTH, .15), PCB_SEAT, PCB_TOP)
    board -= holes_at(BOARD_FIXINGS, 2.85, PCB_SEAT - .2, PCB_TOP + .2)
    seat_contact = board.translate((0, 0, -.1))
    cap_contact = board.translate((0, 0, .3))
    assert not snap.separated(seat_contact, board_cradle), "PCB seats"
    assert not snap.separated(cap_contact, cap), "Hood captures PCB corners"
    assert not snap.separated(board.translate((.45, 0, 0)), board_cradle), "X register"
    assert not snap.separated(board.translate((0, .4, 0)), board_cradle), "Y register"

    def world(part):
        return snap.clock_position(part).translate((0, 0, LID_POSITION))

    top_world = top.translate((0, 0, LID_POSITION))
    assembly = [bottom, top_world, world(cap), world(board), *panels]
    spring_tips = tree_socket()[2].translate((0, 0, LID_POSITION))
    rigid_lid = top_world - spring_tips
    for i, part in enumerate(assembly):
        for j, other in enumerate(assembly[:i]):
            if i >= 4 and j == 1:
                assert snap.separated(part, rigid_lid), "Tree hits rigid socket wall"
                tip_contact = (part ^ spring_tips).volume()
                assert .35 < tip_contact < 1.3, tip_contact
                continue
            assert snap.separated(part, other), (i, j, (part ^ other).volume())
    validate_fasteners(BASE_FIXINGS, bottom.mirror((0, 0, 1)), top_world.mirror((0, 0, 1)),
                       -BASE_SCREW_SEAT, -snap.COVER_SEAM, 3.6)
    top_skin = holes_at(BASE_FIXINGS, SCREW_CLEARANCE, DECK_THICKNESS - .5, DECK_THICKNESS)
    assert abs((top ^ top_skin).volume() - top_skin.volume()) < .025
    validate_fasteners(BOARD_FIXINGS, cap + board, board_cradle,
                       HOOD_SCREW_SEAT, PCB_SEAT, DRIVER_WELL - .1)
    assert flash_slit().intersection(tree.holes(BOARD_FIXINGS, DRIVER_WELL)).is_empty

    opening = prism(box(-24.4, -10.9, 24.4, 10.9), PCB_SEAT - 14, PCB_SEAT)
    headers = prism(box(-22, 11.9, 22, 16.55), PCB_SEAT - 14, PCB_SEAT)
    plug = prism(box(-44, -6.6, -29, 6.6), 4.7, 11.25)
    screen = prism(box(-21.1, -8.0, .9, 3.35), 10.3, ROOF_TOP + .3)
    # The switch height is a nominal envelope until the printed hood is fitted.
    flash_contact = prism(tree.disk(*FLASH_CENTER, 2.5), PCB_TOP, 10.15)
    for volume in (world(opening), world(headers + headers.mirror((0, 1, 0)))):
        assert snap.separated(volume, top_world), (volume ^ top_world).volume()
        assert snap.separated(volume, bottom), (volume ^ bottom).volume()
    assert snap.separated(cap, screen)
    heel_foot = prism(box(-24, -14.9, 24, -14.1), 2.8, 3.5)
    assert (heel_foot ^ top).volume() > heel_foot.volume() - .025
    assert snap.separated(cap, plug) and snap.separated(board_cradle, plug)
    assert snap.separated(cap, flash_contact)
    assert not snap.separated(cap.translate((0, 0, -.5)), flash_contact)
    feed = prism(tree.disk(FEED_X, FEED_X, 4.0), -DECK_EXTRA, DECK_THICKNESS)
    assert snap.separated(top, feed)

    fitted = prism(perf["pcb_profile"](60.5, 40.5), perf["BOARD_SEAT"], perf["BOARD_SEAT"] + 1.7)
    nominal = prism(perf["pcb_profile"](), perf["BOARD_SEAT"], perf["BOARD_TOP"])
    assert snap.separated(fitted, bottom) and snap.separated(fitted, top_world)
    assert not snap.separated(nominal.translate((0, 0, .95)), bottom)
    print("Assembly: eight PA2x6 paths, blind pilot holes, wire clearance, OLED, USB and FLASH checked")


def main():
    bottom = tray()
    board_cradle = cradle()
    top, cap = lid(board_cradle), hood()
    flat_panels = tree_panels()
    panels = [tree.put_upright(panel, angle).translate((0, 0, DECK_EXTRA))
              for panel, angle in zip(flat_panels, (TREE_ANGLE, TREE_ANGLE + 90))]
    validate(bottom, top, cap, board_cradle, panels)
    tree.STL = HERE / "stl"
    tree.STL.mkdir(exist_ok=True)
    for name, part in (
        ("pa2-tray-perfboard-40x60", bottom),
        ("pa2-lid-perfboard-40x60", top),
        ("pa2-oled-usbc-hood", cap.rotate((180, 0, 0))),
        ("tree-a-top-slot", flat_panels[0]),
        ("tree-b-bottom-slot-star", flat_panels[1]),
    ):
        tree.export(name, part)


if __name__ == "__main__":
    main()
