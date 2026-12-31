"""Regression checks for the image and performance test inputs. No Unreal install required."""
import copy
import csv
import contextlib
import io
import json
import math
import random
import re
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest import mock
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from check_dive import ENTRY_EDGE, check_entry_edge
from check_dive import DETAIL_SIZE, DETAIL_FRAMES, check_reflected_detail, check_reflected_motion, detail_region
from check_dive import ASCENT_FRAMES, check_ascent, check_precision, waterline_row, check_portable_exit, check_crest, check_grazing, PORTABLE_FRAMES
from check_dive import check_window, WINDOW_FRAMES
from check_dive import check as check_views, check_entry, check_exit, check_reel, check_reflection, compare as view_change
from check_breakers import meter as breaker_meter, compare as breaker_compare
from gallery import DOCS, check_clip, check_keyframes, check_overlap, check_panel, comparison_files, comparisons, previews, scenes
from film_review import SHOTS as REVIEW_SHOTS
from check_mobile_water import COVERED, EXPOSED, check_motion as check_rock_motion, inspect_water, straight_edge
from check_outlet import drain_edge, meter as outlet_meter
from check_tank import WINDOW as TANK_WINDOW, gauge, meter as tank_meter, contact_height, check_corner as tank_corner
from check_transmission import assess as transmission
from check_stereo import contact as eye_contact, immersion as stereo_immersion, markers as stereo_markers
from check_float import drop, response
from check_falls import FOAM_FRAMES, FOAM_SEQUENCE, check_foam, check_foam_motion, foam_edges, leaves
from check_falls import check_impact_motion, check_spray, column_step, spray_sample
from check_falls import FRAMES, LANDING_FRAMES, check_landing, check_strands, landing_sample, ledger, strands
from check_film import LENGTH, check as check_film, shot
from check_inlet import analyse as exchange
from check_pick import picked
from check_portable import IMPACT_FRAMES, check_impact
from check_portable import check as check_portable, check_launch, check_shallows, coast_metrics, wet_edge, wet_pair
from check_rays import CAMERAS as RAY_CAMERAS, compare as ray_compare, compare_film, compare_raw, film_edge, check_material, comparison_views
from check_render import check_stone, creek_stone, metrics as image_metrics, projected_response, SURVEY_BEDS
from check_render import check_deck, check_glints, check_shallow_sand, check_water, glint_axes, glints, require_native_frame
from check_ripples import CREEK_FRAMES, GLARE_FRAMES, LAUNCH_FRAMES, check_creek, check_glare
from check_ripples import CREST_FRAMES, INLET_FRAMES, check_reflected_crest, check_vertical_edge, crest_stats
from check_ripples import FACE_FRAMES, check_face, check_faces, face_bands
from check_ripples import SHELF_SIZE, check_shelf, shelf_sample, check_trough, trough_sample, check_skyline
from check_ripples import CROSSING_FRAMES, OPENING_FRAMES, check_crossing, check_ledge, check_opening, inspect_region, rim_sample
from check_ripples import SUNSET_FRAMES, check_scale, check as check_ripples, check_sunset, check_bank, check_seabed, measure as ripple_stats
from check_wake import FRAMES as WAKE_FRAMES, check_cells, passage
from check_shore import analyse, samples
from compare_runs import CAMERAS, page as review_page, snapshot, snapshot_paths
from compare_runs import compare_renderers, RENDERERS, SHOTS as RENDER_SHOTS
from profile import combine, compare, grid_height, metadata, profile
from unreal_log import read_log, stereo_mode
from validate import SUITES, plan, run
from water_hlsl import shader


class MaterialTests(unittest.TestCase):
    def test_mobile_underwater_view_needs_no_gbuffer(self):
        # UE scans scene texture references before resolving HLSL conditionals.
        self.assertNotIn("PPI_ShadingModelID",shader("PortableUnderwater"))
        self.assertIn("PPI_ShadingModelID",shader("Underwater"))

    def test_bubble_constants(self):
        # Rederive the resident shader's numbers from the published relations.
        root = Path(__file__).resolve().parents[1]
        code = (root/"Plugins/OpenWater/Shaders/OpenWater.usf").read_text()
        def values(pattern):
            return [float(v) for v in re.search(pattern,code).groups()]
        lo,split,hi = .0005,.002,.005
        def rise(r):
            # Drag of 6 pi mu r v + pi/2 rho r^2 v^2 against buoyancy.
            a,b,c = .006,500*r,4/3*r*r*9810
            return (math.sqrt(a*a+4*b*c)-a)/(2*b)
        coarse,fine = values(r"BubbleRise=float2\(([.0-9]+),([.0-9]+)\)")
        self.assertAlmostEqual(coarse,rise((split+hi)/2),delta=2e-6)
        self.assertAlmostEqual(fine,rise((lo+split)/2),delta=2e-6)
        coarse,fine = values(r"BubbleShare=float2\(([.0-9]+),([.0-9]+)\)")
        self.assertAlmostEqual(fine,math.log(split/lo)/math.log(hi/lo),delta=2e-6)
        self.assertAlmostEqual(coarse+fine,1,delta=1e-6)
        layer = math.pi/(2*math.sqrt(3))*4/3*(hi-lo)/math.log(hi/lo)
        self.assertAlmostEqual(values(r"BubbleLayer=([.0-9]+)")[0],layer,delta=1e-8)
        # The portable reference holds the remaining settings.
        air = (root/"Plugins/OpenWater/Source/OpenWater/Public/OpenWaterAir.h").read_text()
        def setting(name):
            return float(re.search(name+r"=([.0-9]+)f?[,;]",air).group(1))
        burst,most,span,cap = values(r"FoamBurst=1\./([.0-9]+);[\s\S]*?return ([.0-9]+)\*saturate\(\(aeration-1\)/([.0-9]+)\)\*min\(depth,([.0-9]+)\)")
        self.assertEqual((burst,most,span,cap),(setting("Lifespan"),setting("MaxFraction"),
            setting("Full")-setting("Onset"),.5*setting("Eddy")))
        eddy = .125
        self.assertAlmostEqual(values(r"aeration=([.0-9]+)\*churn")[0],
            2*eddy*1000*eddy**2/12/(math.pi*.072),delta=2e-6)
        # Both solvers restore the same rate on cells wider than half an eddy.
        self.assertEqual(values(r"EddyGain\(float cell,float depth\) \{ return lerp\(1,pow\(clamp\(cell/([.0-9]+),1,8\),([.0-9]+)\./([.0-9]+)\),saturate\(depth/([.0-9]+)\)\)"),[.5*eddy,2,3,eddy])
        self.assertEqual(values(r"RaftShare=([.0-9]+);"),[setting("RaftShare")])
        life = re.search(r"SourceScale=([.0-9]+)f/Lifespan;",air).group(1)
        self.assertEqual(values(r"SourceScale=([.0-9]+)/([.0-9]+);"),[float(life),setting("Lifespan")])
        # Match backscatter between bubbles (g=.85) and the water's own phase.
        back = lambda g: (1-g)/(1+g)**2
        scatter = shader("BubbleScatter")
        ratio = float(re.search(r"depthPerLayer=2\*\.9069\*([.0-9]+)",scatter).group(1))
        self.assertAlmostEqual(ratio,back(.85)/back(.24),delta=1e-4)
        # Foam and scattering must split the load without counting bubbles twice.
        self.assertIn("1-.03125/clamp(Cell.x,.03125,.0625)",scatter)
        self.assertIn("*exp(-(air.x+air.y)*.03125/clamp(S.x,.03125,.0625))",shader("Foam"))
        light = (root/"Plugins/OpenWater/Shaders/OpenWaterLight.usf").read_text()
        self.assertIn("*exp(-(air.x+air.y)*.03125/clamp(c.x,.03125,.0625))",light)

    def test_embedded_shaders(self):
        # UE 5.9 stores custom expression source in our uncooked editor assets.
        # Check each consumer, since one shared include may feed several graphs.
        materials = {
            "OpenWater": ("WaterNormal", "WindWaves", "Refraction", "RefractedPath", "Foam", "BubbleScatter", "Caustic"),
            "OpenWaterSides": ("WindWaves",),
            "OpenWaterPortable": ("PortableWater", "PortableRefraction", "RefractedPath"),
            "OpenWaterBend": ("PortableWater", "Refraction"),
            "OpenWaterSubmerged": ("Submerged",),
            "OpenWaterUnderwater": ("ViewRay", "Underwater"),
            "OpenWaterPortableView": ("ViewRay", "PortableUnderwater"),
            "OpenWaterBreakers": ("BreakerMotion", "BreakerSpray"),
            "OpenWaterSheet": ("PourMotion", "Pour"),
            "OpenWaterSpray": ("Spray", "SprayLight"),
            "OpenWaterWakeSpray": ("WakeSpray",),
            "Offshore": ("Offshore", "WindWaves", "OffshoreNormal", "Refraction"),
            "Sand": ("WetSand", "PortableShallows"),
            "Launch": ("Launch",),
            "BasinWindow": ("BasinWindow",),
            "Cedar": ("Cedar",),
        }
        for index in ("01","02"):
            materials["ReefRock"+index] = ("CliffDetail", "PortableShallows")
            materials["FallsRock"+index] = ("CliffDetail",)
        root = Path(__file__).resolve().parents[1]
        for name, sources in materials.items():
            base = "Plugins/OpenWater/Content" if name.startswith("OpenWater") else "Content/WaterLab"
            path = root / base / "Materials" / f"M_{name}.uasset"
            data = path.read_bytes()
            for source in sources:
                with self.subTest(asset=path.name, source=source):
                    code = shader(source).strip()
                    self.assertTrue(code, f"Empty {source}.hlsl")
                    self.assertTrue(any(code.encode(enc) in data for enc in ("utf-8", "utf-16-le")),
                                    f"Rebuild {path.name} with {source}.hlsl and its includes")


class GalleryTests(unittest.TestCase):
    def test_comparison_alignment(self):
        frames = [bytes([n+20, n+20]) for n in range(LENGTH)]
        check_panel(frames, bytes([80,81]), 60)
        for still in (frames[61], bytes([75,85])):
            with self.assertRaises(ValueError):
                check_panel(frames, still, 60)
        with self.assertRaises(ValueError):
            check_panel([frames[60]]*LENGTH, frames[60], 60)

    def test_shared_dive_frames(self):
        first = [bytes([i, i]) for i in range(LENGTH)]
        # Two differently compressed crops from the same frame.
        second = [bytes([i, i+1]) for i in range(30, LENGTH+30)]
        check_overlap(first, first, 0, "trough")
        check_overlap(first, second, 30, "dive")
        for clip,offset in ((second, 0), (second[:-1], 30), (second, LENGTH)):
            with self.assertRaises(ValueError):
                check_overlap(first, clip, offset, "dive")
        second[53] = bytes([25,25])
        with self.assertRaisesRegex(ValueError, "dive at frame 83"):
            check_overlap(first, second, 30, "dive")
        with self.assertRaisesRegex(ValueError, "reflection at frame 113"):
            check_overlap(first, second, 30, "reflection", start=30)

    def test_closeup_keyframes(self):
        check_keyframes(list(range(0,LENGTH,15)))
        check_keyframes(list(range(0,LENGTH,14)))
        for keys in ([],[0],[0,38,84],list(range(1,LENGTH,10)),list(range(0,LENGTH-15,15)),
                     [0,15]+list(range(15,LENGTH,15))):
            with self.assertRaisesRegex(ValueError,"keyframe"):
                check_keyframes(keys)

    def test_offline_comparisons(self):
        entries = {v["key"]:v for v in comparisons()}
        linked = {k for film in scenes().values() for k in film.get("closeups", {})}
        self.assertEqual(linked, set(entries))
        pairs = [k for k,v in entries.items() if v["clip"].get("panels",2)==2]
        self.assertCountEqual([key for key,_,_ in REVIEW_SHOTS], pairs)
        for key in ("ledge","crest","face","mobile","foam","waterline","trough","reflection"):
            self.assertIn(key,entries)
        for view in entries.values():
            movie, *images = comparison_files(view)
            self.assertTrue((DOCS/movie).is_file())
            sizes = set()
            for image in images:
                with (DOCS/image).open("rb") as stream:
                    header = stream.read(24)
                self.assertTrue(header.startswith(b"\x89PNG\r\n\x1a\n"))
                sizes.add(struct.unpack(">II",header[16:24]))
            self.assertEqual(len(sizes),1)
            w,h = sizes.pop()
            self.assertEqual(w*9,h*16)
        for side in ("revised","original"):
            self.assertIn(f"trough-mobile-{side}.png",comparison_files(entries["trough"]))
        wave = entries["face"]
        self.assertEqual(comparison_files(wave)[-2:],["face-path-revised.png","face-path-original.png"])
        with self.assertRaises(ValueError):
            comparison_files({**wave,"traced":{"original":wave["file"]}})
        view = entries["ledge"]
        for kind in ("shelf","normals"):
            for side in ("revised","original"):
                self.assertIn(f"ledge-{kind}-{side}.png",comparison_files(view))
        for bad in ({"file":"../Docs/*"},{"key":".."},{"modes":{view["file"]:"Same image"}},
                    {"bed":{"original":view["file"]}}, {"normals":{}}, {"shelf":None}, {"mobile":{}},
                    {"bed":{"revised":"../Docs/ledge-dry","original":"../Docs/wrong-view"}},
                    {"clip":dict(view["clip"],panels=3)},{"clip":dict(view["clip"],key=120)}):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                comparison_files({**view,**bad})

    def test_gallery_previews(self):
        entries = scenes()
        for name in ("tank","dive","outlet","buoy","breakers"):
            self.assertIn(name,entries)
        for scene in entries.values():
            poster, clip = previews(scene)
            self.assertTrue((DOCS/poster).is_file())
            check_clip(DOCS/clip)
        with self.assertRaises(ValueError):
            check_clip(DOCS/poster)


class OutletTests(unittest.TestCase):
    def test_double_rim(self):
        def grate(edge, gap=0):
            top = [202]*edge + [162]*4 + [201]*gap
            return b"".join(bytes([v])*16 for v in top+[178]*(106-len(top)))
        self.assertEqual(drain_edge(grate(71)),461)
        for broken in (grate(37,28),grate(65,14),grate(94),bytes(106*16),bytes(122)):
            with self.assertRaises(ValueError):
                drain_edge(broken)

    def test_paired_readings(self):
        log = ("WaterLab: View Creek 1920 x 1080, camera=1, optics=0\n"
               "WaterLab: Paired basins 100 x 75 closed=0 sides=1 ray=0\n"
               "WaterLab: Outlet seconds=16 travel=1 upper=62.6608 lower=122.912 "
               "out=64 in=64 upperCm=-8.6 lowerCm=-0.6 balance=0 stale=0\n")
        self.assertEqual(outlet_meter(log,"Late",1,480)["out"],64)
        for bad in ("seconds=16","upper=62.6608","lower=122.912","in=64","balance=0","stale=0",
                    "travel=1","closed=0","sides=1","camera=1","upperCm=-8.6","lowerCm=-0.6"):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                outlet_meter(log.replace(bad,bad.split("=")[0]+"=99"),"Late",1,480)
        with self.assertRaises(ValueError):
            outlet_meter(log.replace("balance=0","balance=nan"),"Late",1,480)
        closed = log.replace("closed=0","closed=1").replace("travel=1","travel=0")
        with self.assertRaises(ValueError):
            outlet_meter(closed,"Closed",1,480)
        rest = closed.replace("=64","=0").replace("62.6608","126.6608").replace("122.912","58.912")
        self.assertEqual(outlet_meter(rest.replace("-8.6","0").replace("-0.6","-9.2"),"Closed",1,480)["out"],0)


class TankTests(unittest.TestCase):
    def test_track_gauge(self):
        self.assertGreater(gauge(bytes([45])*195 + bytes([156])*1021),27)
        with self.assertRaises(ValueError):
            gauge(bytes([119])*195 + bytes([151])*1021)

    def test_meter_and_window(self):
        line = ("WaterLab: Tank 100 x 75 drive=1 sides=1 ray=0\n"
                "WaterLab: View Creek 1920 x 1080, camera=1, optics=0\n"
                "WaterLab: Stroke seconds=7.4000004 x=-28.80406 min=0.1126 max=0.3120 "
                "edge22=0.2235 edge77=0.1323 litres=126.660799 error=0.00000067 stale=0\n")
        self.assertAlmostEqual(tank_meter(line, "Brake")["edge22"],.2235)
        for old,new in (("drive=1","drive=0"),("stale=0","stale=1"),("28.80","28.78"),
                        ("126.66","126.56"),("0.2235","0.121"),("0.3120","nan")):
            with self.subTest(old=old), self.assertRaises(ValueError):
                tank_meter(line.replace(old,new),"Brake")
        def stripe(at):
            return b"".join(bytes([75 if j==at else 205 if j<at else 145])*TANK_WINDOW for j in range(486))
        self.assertEqual(contact_height(stripe(245)),0)
        self.assertAlmostEqual(contact_height(stripe(142)),5,delta=.05)
        self.assertAlmostEqual(contact_height(stripe(348)),-5,delta=.05)
        with self.assertRaises(ValueError):
            contact_height(bytes([111])*TANK_WINDOW*486)
        frame = bytearray(bytes((197,194,189))*(320*180))
        self.assertEqual(tank_corner(frame),0)
        for i in range(9,20):
            p=3*(320*90+220+i)
            frame[p:p+3]=bytes((23,24,31))
        with self.assertRaises(ValueError):
            tank_corner(frame)

    def test_tank_contact_rejects_a_local_reflection(self):
        # A dark glint 56 pixels above the wet edge wins a single strip.
        # The glass contact slopes in either direction across the window.
        def patch(slope=None, hole=False):
            pixels=bytearray([150])*(TANK_WINDOW*486)
            for col in range(TANK_WINDOW):
                offset=col//4-TANK_WINDOW//8
                if abs(offset)<=1:
                    pixels[84*TANK_WINDOW+col]=25
                if slope is not None and (offset or not hole):
                    pixels[(140+slope*offset)*TANK_WINDOW+col]=115
            return pixels
        for slope in (-4,-3,0,2,4):
            self.assertAlmostEqual(contact_height(patch(slope)),5.08,delta=.05)
        for invalid in (patch(),patch(3,hole=True),patch(3)[:-1]):
            with self.assertRaises(ValueError):
                contact_height(invalid)


class TransmissionTests(unittest.TestCase):
    def test_stereo_marker_in_each_eye(self):
        def markers(layer=(True,True), leak=False):
            frame = bytearray(bytes((20,103,108))*(320*180))
            def fill(x,y,w,h,rgb):
                for row in range(y,y+h):
                    start = (row*320+x)*3
                    frame[start:start+3*w] = bytes(rgb)*w
            for x,active in zip((105,214),layer):
                fill(x-36,73,12,8,(220,45,45))
                if active:
                    fill(x-20,67,40,30,(202,56,64))
                if not leak:
                    fill(x-2,60,5,40,(102,92,85))
            return bytes(frame)
        solid = markers()
        empty = markers((False,False))
        self.assertEqual(stereo_markers(solid,solid,empty), {"left":1., "right":1.})
        for bad in (empty, markers((True,False)), markers((False,True)), markers(leak=True)):
            with self.assertRaises(ValueError):
                stereo_markers(bad,solid,empty)
        with self.assertRaises(ValueError):
            stereo_markers(solid,solid,solid)

    def test_stereo_waterline_contact(self):
        dry = dict(left=20445,right=17692)
        wet = dict(left=0,right=0)
        self.assertEqual(eye_contact(wet,dry)["wet"],wet)
        for bad in (dict(wet,left=2086),dict(wet,right=1878)):
            with self.assertRaises(ValueError):
                eye_contact(bad,dry)
        with self.assertRaises(ValueError):
            eye_contact(wet,wet)

    def test_stereo_waterline(self):
        air = bytes(320*180*3)
        water = bytes([60])*len(air)
        line = bytes(320*132*3)+water[320*132*3:]
        self.assertEqual(stereo_immersion(line,air,0)["right"]["onset"],132)
        self.assertEqual(stereo_immersion(water,air,-45)["left"]["upper"],60)
        for bad,z in ((air,0),(water,0),(line,-45),((water[:480]+air[:480])*180,-45)):
            with self.assertRaises(ValueError):
                stereo_immersion(bad,air,z)

    def test_surface_occlusion_and_opacity(self):
        # Match the test's regions while keeping the silhouette simple.
        def marker(tone=0, leak=False, shift=0, missing=False):
            frame = bytearray(bytes((20,103,108))*(320*180))
            def fill(x,y,w,h,rgb):
                for row in range(y,y+h):
                    start = (row*320+x)*3
                    frame[start:start+3*w] = bytes(rgb)*w
            if not missing:
                fill(47,70,24,15,(195,40,34))
            if tone:
                fill(101+shift,55,116,63,(tone,56,64))
            if not leak:
                fill(153,46,13,80,(102,92,85))
            return bytes(frame)
        layer = marker(202)
        empty = marker()
        frames = dict(Empty=empty, Layer=layer, Solid=layer, Standard=empty, Restored=empty, Replaced=layer,
                      PosedLayer=layer, PosedSolid=layer, Faint=marker(72))
        self.assertEqual(transmission(frames)["overlap"]["layer"],1.)
        for case,bad in (("Restored",layer),("Layer",empty),("Faint",layer),("Faint",empty),
                         ("Layer",marker(175,leak=True)),("Layer",marker(175,missing=True)),
                         ("PosedLayer",marker(202,shift=7)),("Replaced",empty)):
            with self.subTest(case=case), self.assertRaises(ValueError):
                transmission({**frames,case:bad})


class ValidationTests(unittest.TestCase):
    def test_stereo_is_optional(self):
        stereo = dict(plan(["stereo"],True))
        self.assertEqual(len(stereo),19)
        self.assertNotIn("stereo-check",dict(plan(SUITES)))
        self.assertEqual(stereo["stereo-check"][-1],"Tools/check_stereo.py")
        for name in ("separate", "instanced"):
            prefix = "stereo-"+name
            for pct in (50,100):
                layer = stereo[f"{prefix}-layer-{pct}"]
                self.assertEqual(layer[-6:],["-Stereo", name.capitalize(), "-InputPercent", str(pct), "-LayerMode", "Layer"])
                self.assertEqual(stereo[f"{prefix}-solid-{pct}"],layer[:-1]+["Solid"])
            for z in (0,-45):
                eye = f"{prefix}-eye{z}"
                self.assertEqual(stereo[eye][-3:],["-Underwater","-EyeCM",str(z)])
                self.assertEqual(stereo[eye+"-control"],stereo[eye]+["-NoView"])

    def test_closeups_are_a_subset_of_appearance(self):
        close = dict(plan(["closeups"]))
        full = dict(plan(["appearance"]))
        self.assertLess(close.items(),full.items())
        self.assertEqual(list(plan(["appearance","closeups"])),list(full.items()))
        self.assertIn("build",close)
        self.assertNotIn("build",dict(plan(["closeups"],skip_build=True)))
        self.assertIn(f"-SampleFrames ({INLET_FRAMES.start}..{INLET_FRAMES[-1]})",close["inlet-frames"][-1])
        self.assertIn("--inlet",close["inlet-reflections"])
        for job in ("opening-ledge","opening-descent","opening-detail","cove-shelf","crossing-ripples","creek-stone",
                    "sunset-crest","sunset-ripples","falls-foam","appearance-glare-check"):
            self.assertIn(job,close)

    def test_shared_build_and_backend(self):
        jobs = list(plan(SUITES))
        self.assertEqual(len(jobs), len(dict(jobs)))
        commands = dict(jobs)
        self.assertIn("build", commands)
        self.assertEqual(commands["server"][-3:],["Tools/lab.ps1","Server","-SkipBuild"])
        self.assertNotIn("build", dict(plan(SUITES, skip_build=True)))
        self.assertNotIn("build", dict(plan(["portable"])))
        for target,width,rows in (("narrow-creek",384,160),("portable-narrow-creek",64,32),("mobile-narrow-creek",64,32)):
            self.assertEqual(commands[target][-7:],["-Scene","Creek","-Widths",str(width),"-GridRows",str(rows),"-SkipBuild"])
        self.assertIn("-Vulkan", commands["vulkan-survey-compare"])
        self.assertIn("--vulkan", commands["vulkan-survey"])
        self.assertNotIn("--vulkan", commands["appearance-survey"])
        self.assertEqual(commands["comparison-clips"][-2:],["Tools/gallery.py","--check-pairs"])
        self.assertIn(",".join(map(str,(*CREST_FRAMES,*SUNSET_FRAMES))), commands["sunset-frames"][-1])
        self.assertIn("--crest", commands["sunset-crest"])
        self.assertIn("--sunset", commands["sunset-ripples"])
        self.assertEqual(commands["crossing-frames"][-4:], ["-Frame","334","-ClipFrames","69"])
        self.assertIn("--crossing", commands["crossing-ripples"])
        for prefix,folder in (("",""), ("vulkan-","Vulkan/"), ("cooked-","Packaged/")):
            entry = prefix+"opening"
            self.assertIn("-SampleFrames ((0..85)+(147..152))",commands[entry+"-frames"][-1])
            self.assertEqual(commands[entry+"-detail"][-3:],["--detail","--folder",f"build/Shore/{folder}Dive"])
        self.assertIn("--descent",commands["opening-descent"])
        self.assertIn("--opening",commands["opening-ledge"])
        for height in (720,1440,2160):
            self.assertEqual(commands[f"opening-{height}-frames"][-1],commands["opening-frames"][-1].replace("0..85","0..29")+f" -Height {height}")
            self.assertEqual(commands[f"opening-{height}-ledge"],commands["opening-ledge"]+["--height",str(height)])
            self.assertEqual(commands[f"opening-{height}-detail"],commands["opening-detail"]+["--height",str(height)])
        self.assertIn("-MobilePreview -Height 720",commands["mobile-opening-720-frames"][-1])
        self.assertEqual(commands["mobile-opening-720-detail"][-4:],["build/Shore/MobilePreview/Dive","--portable","--height","720"])
        self.assertEqual(commands["mobile-opening-720-ledge"][-3:],["--mobile","--height","720"])
        for pct in (50, 100):
            self.assertEqual(commands[f"waterline-{pct}"], commands["waterline-frame"]+["-InputPercent",str(pct)])
        self.assertIn("--scale", commands["waterline-scale"])
        self.assertEqual(commands["ledge-frame"][-5:],["-Camera","3","-Frame","343","-HideBreakers"])
        self.assertIn("--ledge",commands["ledge-shadow"])
        for backend in ("mobile","portable"):
            survey=commands[backend+"-survey"]
            self.assertIn("Survey",survey)
            self.assertIn("Profile",commands[backend+"-profile"])
            mode = "-MobilePreview" if backend=="mobile" else "-Portable"
            for action in ("Delivery","Swash","Exchange","Breakers"):
                self.assertEqual(commands[backend+"-"+action.lower()][-3:], [action,mode,"-SkipBuild"])
            self.assertEqual(commands[backend+"-survey-unloaded"],survey+["-NoLoad"])
            self.assertEqual(commands[backend+"-survey-buoy"],survey+["-Buoy"])
            self.assertEqual(commands[backend+"-glare-frames"],survey+["-Frame","166","-ClipFrames","30"])
            self.assertIn("--glare",commands[backend+"-glare-check"])
            self.assertEqual("--mobile" in commands[backend+"-glare-check"],backend=="mobile")
        self.assertIn(f"({FOAM_SEQUENCE.start}..{FOAM_SEQUENCE[-1]})",commands["mobile-falls-frames"][-1])
        self.assertIn("--landing-motion",commands["mobile-falls-contact"])
        self.assertEqual(commands["mobile-impact-frames"],commands["mobile-inlet"]+["-Frame","469","-ClipFrames","36"])
        self.assertEqual(commands["mobile-impact-check"][-2:],["--mobile","--impact"])
        for path in ("Forward","DeferredFallback","Deferred"):
            job = "mobile-water-"+path.lower()
            self.assertEqual(commands[job][-2:],["-MobilePath",path])
            if path!="Deferred":
                self.assertEqual(commands[job+"-distortion"],commands[job]+["-MobileDistortion"])
        self.assertNotIn("mobile-water-deferred-distortion",commands)
        self.assertIn("Tools/check_mobile_water.py",commands["mobile-water-check"])
        self.assertEqual(commands["mobile-wave-distortion"],commands["mobile-wave-deferredfallback"]+["-MobileDistortion"])
        self.assertEqual(commands["mobile-wave-deferred"][-6:],["-Frame","151","-ClipFrames","120","-MobilePath","Deferred"])
        self.assertEqual(commands["portable-wave"],commands["mobile-wave-deferred"][:-2]+["-Portable"])
        self.assertEqual(commands["mobile-wave-check"][-2:],["--motion","--portable"])
        for group in ("portable","mobile"):
            self.assertIn("Dive",commands[group+"-dive"])
            self.assertIn("Precision",commands[group+"-precision"])
        self.assertIn(",".join(map(str,WINDOW_FRAMES)),commands["dive-frames"][-1])
        self.assertTrue(set(WINDOW_FRAMES).issubset(PORTABLE_FRAMES))
        self.assertEqual(set(ENTRY_EDGE),set(range(85,89)))
        self.assertTrue(set(ENTRY_EDGE).issubset(PORTABLE_FRAMES))
        self.assertTrue(set(DETAIL_FRAMES).issubset(PORTABLE_FRAMES))
        self.assertIn(",".join(map(str,DETAIL_FRAMES)),commands["dive-frames"][-1])
        for group,folder in (("portable-dive","Portable"),("mobile-dive","MobilePreview"),
                             ("mobile-dive-forward","MobilePreview/Forward"),
                             ("mobile-dive-deferred","MobilePreview/Deferred"),
                             ("mobile-dive-bend","MobilePreview/Distortion"),
                             ("mobile-dive-forward-bend","MobilePreview/Forward/Distortion")):
            self.assertIn(",".join(map(str,(*OPENING_FRAMES,*PORTABLE_FRAMES))),commands[group+"-frames"][-1])
            controls=commands[group+"-window-control"][-1]
            self.assertIn("-NoView -SampleFrames 82,"+",".join(map(str,WINDOW_FRAMES)),controls)
            opening=commands[group+"-opening"]
            self.assertIn("--opening",opening)
            self.assertIn(f"build/Shore/{folder}/Dive/Samples",opening)
            self.assertEqual("--mobile" in opening,folder!="Portable")
            args=commands[group+"-crossing"]
            self.assertEqual(args[-4:],["--samples","--portable","--folder",f"build/Shore/{folder}/Dive"])
        self.assertIn("-NoBed",commands["mobile-dive-ambient"][-1])
        self.assertIn("-MobilePreview",commands["mobile-dive-ambient"][-1])
        self.assertEqual(commands["mobile-dive-reflection"][-4:],
                         ["--reflection","--portable","--folder","build/Shore/MobilePreview/Dive"])
        self.assertEqual(commands["mobile-film-control"],commands["mobile-film"]+["-Solver","FirstOrder"])
        self.assertIn(f"({FOAM_SEQUENCE.start}..{FOAM_SEQUENCE[-1]})",commands["falls-frames"][-1])
        self.assertIn("--foam-motion",commands["falls-foam"])
        self.assertIn(f"({CREEK_FRAMES.start}..{CREEK_FRAMES[-1]})",commands["creek-frames"][-1])
        self.assertIn("--creek",commands["creek-stone"])
        self.assertIn("-Scene Creek -HideSurface",commands["creek-bed"][-1])
        self.assertIn("-SampleFrames 0,30,113",commands["creek-bed"][-1])
        self.assertIn("-Underwater -NoView -HideSurface",commands["cove-bed"][-1])
        self.assertIn("-Underwater -BedNormals",commands["cove-normals"][-1])
        self.assertIn("-SampleFrames 0,24",commands["cove-normals"][-1])
        self.assertIn("--shelf",commands["cove-shelf"])
        for suite,prefix in (("appearance",""),("vulkan","Vulkan/")):
            capture=commands[suite+"-glare-frames"]
            self.assertEqual("-Vulkan" in capture,bool(prefix))
            self.assertIn("Survey",capture)
            self.assertEqual(capture[capture.index("-Frame")+1:][:3],["90","-ClipFrames","120"])
            self.assertEqual(commands[suite+"-glare-check"][-2:],["--glare",f"build/Survey/{prefix}Frame90/Clip120"])
        self.assertEqual(commands["mobile-survey-shade"],commands["mobile-survey"]+["-NoShallows"])
        self.assertIn("Transmission",commands["transmission"])
        self.assertIn("Slosh",commands["slosh"])
        self.assertIn("Drain",commands["drain"])
        self.assertIn("-Outlet",commands["outlet-frame"][-1])
        self.assertIn("--packaged",commands["cooked-outlet"])
        self.assertEqual(commands["cooked-daylight"][1:],["Tools/check_render.py","--packaged"])
        self.assertLess(list(commands).index("cooked"),list(commands).index("cooked-daylight"))

    def test_motion_sequences_match_the_desktop_control(self):
        commands = dict(plan([*SUITES,"rays"]))
        for prefix,mode in (("dxr","RayTracing"),("vulkan","Vulkan"),("cooked","Packaged")):
            base = commands["appearance-glare-frames"]
            expected = [("-Packaged" if arg=="-SkipBuild" else arg) for arg in base] if prefix=="cooked" else base+["-"+mode]
            self.assertEqual(commands[prefix+"-glare-frames"],expected)
            self.assertEqual(commands[prefix+"-glare-check"][-2:],["--glare",f"build/Survey/{mode}/Frame90/Clip120"])
            if prefix=="cooked":
                self.assertLess(list(commands).index("cooked"),list(commands).index("cooked-glare-frames"))
            for scene,folder,checks in (("opening","Shore/{}/Dive",("ledge","descent")),
                                        ("sunset","Shore/{}/Breakers",("crest","ripples")),
                                        ("creek","Creek/{}",("stone",))):
                job=f"{prefix}-{scene}-frames"
                capture=commands[job][-1]
                base=commands[f"{scene}-frames"][-1]
                expected=base.replace("-SkipBuild","-Packaged") if prefix=="cooked" else base+" -"+mode
                self.assertEqual(capture,expected)
                if prefix=="cooked":
                    self.assertLess(list(commands).index("cooked"),list(commands).index(job))
                for step in checks:
                    self.assertEqual(commands[f"{prefix}-{scene}-{step}"],
                                     commands[f"{scene}-{step}"]+[f"build/{folder.format(mode)}/Samples"])

    def test_dxr_is_optional(self):
        self.assertNotIn("dxr-tests",dict(plan(SUITES)))
        optional = dict(plan(["rays"]))
        self.assertIn("-RayTracing",optional["dxr-tests"])
        self.assertIn("-RayTracing",optional["dxr-mcp"])
        self.assertIn("-RayTracing",optional["dxr-opening-frames"][-1])
        self.assertIn("(147..152)",optional["dxr-opening-frames"][-1])
        self.assertEqual(optional["dxr-opening-detail"][-3:],["--detail","--folder","build/Shore/RayTracing/Dive"])
        self.assertEqual(optional["dxr-opening-ledge"][-2:],["--opening","build/Shore/RayTracing/Dive/Samples"])
        self.assertIn("-FlatControl",optional["dxr-flat"])
        self.assertIn("-RawPath",optional["dxr-raw"])
        self.assertIn("-Underwater",optional["dxr-waterline-path"])
        self.assertIn("-PathSamples",optional["dxr-beach-path"])
        self.assertNotIn("-RayTracing",optional["dxr-beach-lumen"])
        self.assertIn("-Sunset",optional["dxr-sunset-path"])
        self.assertIn("-Buoy",optional["dxr-buoy-hardware"])
        self.assertIn("Dive/Eye0/NoView/Frame343/Path96",RAY_CAMERAS["waterline"].files())
        self.assertIn("../../Survey/RayTracing/Buoy/Frame90/Path96",RAY_CAMERAS["buoy"].files())
        views = comparison_views()["views"]
        self.assertEqual([v["key"] for v in views],list(RAY_CAMERAS))
        self.assertEqual(RAY_CAMERAS["opening"].files(),
                         ("Dive/NoView/FilmFrame0/Path96", "Dive/FilmFrame0/Lumen", "../Dive/FilmFrame0/Lumen"))
        for renderer in ("lumen","hardware","path"):
            command = optional[f"dxr-opening-{renderer}"]
            self.assertIn("-Underwater",command)
            self.assertNotIn("-Frame",command)
            self.assertEqual(command[command.index("-FilmFrame")+1],"0")
        self.assertEqual(optional["dxr-crest-path"][-5:],["-FilmFrame","248","-Breakers","-PathSamples","96"])
        self.assertEqual(RAY_CAMERAS["crest"].files()[0],"Breakers/FilmFrame248/Path96")
        self.assertEqual(len(views),9)
        self.assertEqual(sum(1+len(view["modes"]) for view in views),30)

    def test_failed_job_stops_suite(self):
        steps = [("ok", [sys.executable, "-c", "print(5)"]),
                 ("failed", [sys.executable, "-c", "raise SystemExit(7)"]),
                 ("skipped", [sys.executable, "-V"])]
        with tempfile.TemporaryDirectory() as root:
            folder = Path(root) / "job"
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(run(steps, folder), 1)
            result = json.loads((folder / "report.json").read_text(encoding="utf-8"))
            self.assertEqual(result["status"], "failed")
            self.assertEqual([x["exit_code"] for x in result["steps"]], [0, 7])
            self.assertEqual((folder / "ok.log").read_text().strip(), "5")
            self.assertFalse((folder / "skipped.log").exists())


def png_header(width=1920, height=1080):
    return b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR" + struct.pack(">II", width, height)


def png_luma(path, width, height):
    """Decode an 8-bit RGB or RGBA PNG. The hosted runner has no ffmpeg."""
    data = path.read_bytes()
    packed, i = b"", 8
    while i < len(data):
        size, kind = struct.unpack_from(">I4s",data,i)
        body = data[i+8:i+8+size]
        if kind == b"IHDR":
            w, h, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB",body)
            if (w,h,depth,interlace) != (width,height,8,0) or colour not in (2,6):
                raise ValueError(f"Unexpected PNG layout in {path.name}")
            n = 3 if colour == 2 else 4
        elif kind == b"IDAT":
            packed += body
        i += size+12
    raw, stride = zlib.decompress(packed), width*n
    above, out = bytes(stride), bytearray()
    for y in range(height):
        start = y*(stride+1)
        mode, row = raw[start], bytearray(raw[start+1:start+1+stride])
        for x in range(stride):
            a = row[x-n] if x >= n else 0
            b = above[x]
            c = above[x-n] if x >= n else 0
            if mode == 4:
                p = a+b-c
                pa, pb, pc = abs(p-a), abs(p-b), abs(p-c)
                add = a if pa <= pb and pa <= pc else b if pb <= pc else c
            else:
                add = (0,a,b,(a+b)//2)[mode]
            row[x] = (row[x]+add) & 255
        out += bytes((77*row[x]+150*row[x+1]+29*row[x+2]+128)>>8 for x in range(0,stride,n))
        above = row
    return bytes(out)


class CaptureTests(unittest.TestCase):
    def test_thin_film(self):
        self.assertEqual(film_edge(bytes(range(64))*64),4)
        with self.assertRaisesRegex(ValueError,"Hard transition"):
            film_edge(bytes([130]*27+[150]*37)*64)

    def test_film_camera_timing(self):
        def frame(level):
            return bytes([level])*(320*180*3)
        still, first, following = frame(110),frame(111),frame(115)
        shot = RAY_CAMERAS["opening"]
        self.assertEqual(compare_film(shot,still,first,following)["first"]["frame"],1)
        for bad in ((still,following,first), (still,first,first), (still,frame(113),frame(120))):
            with self.assertRaisesRegex(ValueError,"timing"):
                compare_film(shot,*bad)
        shifted = bytearray(still)
        x,y,w,h = RAY_CAMERAS["opening"].patch
        for j in range(y,y+h):
            pos = 3*(j*320+x)
            shifted[pos:pos+w*3] = bytes([113])*w*3
        with self.assertRaisesRegex(ValueError,"water"):
            compare_film(shot,still,shifted,frame(120))

    def test_path_tracing_controls(self):
        def rgb(*pixel):
            return bytes(pixel)*20
        example = dict(water=rgb(10,90,120), offshore=rgb(20,90,105),
                       bank=rgb(80,65,50), sky=rgb(150,170,220),
                       foam=bytes([218]*6+[130]*54))
        flat = dict(example, water=rgb(30,110,140), offshore=rgb(30,100,115))
        old = dict(example, water=rgb(25,110,120), offshore=rgb(10,80,75))
        self.assertEqual(compare_raw(example,dict(example,water=rgb(11,89,121)))["water"],1)
        with self.assertRaisesRegex(ValueError,"against raw"):
            compare_raw(example,flat)
        self.assertEqual(ray_compare(example,flat,old)["bright_foam_fraction"],.1)
        for bad in (example, dict(old,offshore=example["offshore"]),
                    dict(flat,sky=rgb(0,0,0)), dict(flat,bank=rgb(0,0,0))):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                ray_compare(example,bad,old)
        with self.assertRaises(ValueError):
            ray_compare(example,flat,example)
        check_material(example["water"],"water")
        check_material(bytes([124,115,119,125,180,106])*20,"lit","creek")
        for color in (rgb(126,135,100),bytes([55,50,45,56,88,52])*20,rgb(120,107,92)):
            with self.assertRaisesRegex(ValueError,"lighting"):
                check_material(color,"poor exposure","creek")
        for color in (rgb(120,107,92),rgb(95,95,95)):
            with self.assertRaisesRegex(ValueError,"Missing water"):
                check_material(color,"gray fallback")
        for bad in (dict(example,foam=rgb(190,190,190)), dict(example,foam=rgb(205,205,205))):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                ray_compare(bad,flat,old)

    def test_float_drop(self):
        def trace():
            yield "WaterLab: Flotation mass=16.75516 litres=33.510322 points=1 gravity=9.8 resident=1"
            yield "WaterLab: Concurrent probe depth=1.000000"
            for i in range(1,271):
                x = 0 if i<=240 else 2 if i<=255 else 4
                z = .5 if i==1 else -.15 if i==20 or x else 0
                yield (f"WaterLab: Float frame={i} x={x} y=0 z={z} tilt=0 seconds=0 age=0 "
                       f"sampled={int(x!=4)} wet={int(not x)} litres={0 if x else 16.755} fz={0 if x else 164.2}")
        log = "\n".join(trace())
        self.assertEqual(drop(log,True)["minimum_z_m"],-.15)
        for old,new in [("depth=1","depth=0"),("age=0","age=4"),("fz=164.2","fz=30"),
                        ("litres=0 fz=0","litres=2 fz=1"),("wet=1","wet=nan")]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                drop(log.replace(old,new),True)

    def test_buoy_response(self):
        lines = ["WaterLab: Flotation mass=14.47646 litres=28.952917 points=4 gravity=9.8 resident=1",
                 "WaterLab: Launch load=1 speed=4"]
        for i in range(1,181):
            lines.append(f"WaterLab: Float frame={i} x=-6 y=0 z=0.0 tilt=0 seconds={max(0,i-3)/30} "
                         "age=2 sampled=4 wet=4 litres=14.47646 fz=141.87")
        flat = "\n".join(lines)
        wake = flat.replace("frame=90 x=-6 y=0 z=0.0 tilt=0","frame=90 x=-6 y=0 z=0.04 tilt=3")
        self.assertEqual(response(wake,True)["peak_heave_m"],.04)
        self.assertEqual(response(flat.replace("load=1","load=0"),False)["peak_heave_m"],0)
        with self.assertRaisesRegex(ValueError,"failed to move"):
            response(flat,True)
        with self.assertRaisesRegex(ValueError,"Lost support"):
            response(wake.replace("sampled=4 wet=4","sampled=0 wet=0",2),True)
        with self.assertRaisesRegex(ValueError,"Motion without"):
            response(wake.replace("load=1","load=0"),False)
        with self.assertRaisesRegex(ValueError,"clock"):
            response(wake.replace("seconds=0.","seconds=50."),True)

    def test_review_snapshots(self):
        header = png_header()
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            first,second = root/"v1 #1",root/"v2"
            for name in CAMERAS:
                path = root/name/"Lumen.png"
                if name=="Eye343":
                    path = root/"Shore"/"Dive"/"Eye0"/"Frame343"/"Lumen.png"
                path.parent.mkdir(parents=True,exist_ok=True)
                path.write_bytes(header)
            snapshot(first,root)
            with self.assertRaises(FileExistsError):
                snapshot(first,root)
            opening = root/"Shore"/"Dive"/"Samples"
            opening.mkdir(parents=True)
            (opening/"Frame0000.png").write_bytes(header+b"original")
            (opening/"reel.log").write_text(
                "LogInit: Command Line: private-machine\n"
                "WaterLab: View Shore 1920 x 1080, camera=0, optics=0\n"
                "WaterLab: Grid 384 x 288, cell 0.062500 m\n"
                "LogRHI: RHI D3D12 with Feature Level SM6 is supported and will be used.",
                encoding="utf-8")
            snapshot(second,root)
            manifest=(second/"inputs.json").read_text(encoding="utf-8")
            self.assertNotIn("private-machine",manifest)
            self.assertNotIn(str(root),manifest)
            entry=json.loads(manifest)["Opening.png"]
            self.assertEqual(entry["source"],"Shore/Dive/Samples/Frame0000.png")
            self.assertEqual(entry["grid"],"384 x 288, cell 0.062500 m")
            self.assertIn("SM6",entry["rhi"])
            self.assertIn("camera=0",entry["view"])
            page = second/"index.html"
            review_page(page,snapshot_paths(first),snapshot_paths(second))
            text = page.read_text(encoding="utf-8")
            self.assertIn("../v1%20%231/Eye343",text)
            self.assertNotIn("__CONFIG__",text)
            self.assertNotIn(str(root),text)
            self.assertNotIn('"key": "opening"',text)
            review_page(page,snapshot_paths(second),snapshot_paths(second))
            self.assertIn('"key": "opening"',page.read_text(encoding="utf-8"))
            (second/"Opening.png").write_bytes(header+b"wrong still")
            with self.assertRaisesRegex(ValueError,"Snapshot was changed"):
                snapshot_paths(second)
            (first/"inputs.json").unlink()
            self.assertEqual(set(snapshot_paths(first)),set(CAMERAS))
            for invalid in (b"bad", header[:-1], header.replace(b"IHDR", b"IDAT")):
                path.write_bytes(invalid)
                with self.assertRaises(ValueError):
                    snapshot(root/"v3",root)
            self.assertFalse((root/"v3").exists())

    def test_cpu_review_snapshots(self):
        header = png_header()
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for mode in ("Portable","MobilePreview"):
                # A desktop photo cannot silently stand in for a missing CPU view.
                desktop = root/"Shore"/"Dive"/"Samples"/"Frame0000.png"
                desktop.parent.mkdir(parents=True,exist_ok=True)
                desktop.write_bytes(header+b"desktop")
                src = ["Creek/{}/Clear", "Inlet/{}/Base", "Shore/{}/Base", "Survey/{}/Base",
                       "Falls/{}/Delivery/Frame0060"]
                if mode=="MobilePreview":
                    src.append("Shore/{}/Samples/Frame0340")
                for frame in src:
                    path = root/(frame.format(mode)+".png")
                    path.parent.mkdir(parents=True,exist_ok=True)
                    path.write_bytes(header+frame.encode())
                out = root/mode
                snapshot(out,root,mode)
                photos = snapshot_paths(out,mode)
                self.assertEqual(len(photos),len(src))
                self.assertTrue(photos["Falls"].read_bytes().endswith(b"0060"))
                review_page(out/"index.html",photos,photos,mode)
                text = (out/"index.html").read_text(encoding="utf-8")
                self.assertIn(mode+"Creek",text)
                self.assertNotIn("Eye343",text)
                self.assertEqual("Frame 340" in text,mode=="MobilePreview")
                near = root/"Shore"/mode/"Dive"/"Samples"/"Frame0000.png"
                near.parent.mkdir(parents=True)
                near.write_bytes(header+mode.encode())
                updated = root/(mode+"-new")
                snapshot(updated,root,mode)
                latest = snapshot_paths(updated,mode)
                self.assertEqual(latest["Opening"].read_bytes(),near.read_bytes())
                page = updated/"index.html"
                review_page(page,photos,latest,mode)
                self.assertNotIn(mode+"Opening",page.read_text(encoding="utf-8"))
                review_page(page,latest,latest,mode)
                self.assertIn(mode+"Opening",page.read_text(encoding="utf-8"))

    def test_renderer_page(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            def render(stem):
                file = root/(stem+".png")
                file.parent.mkdir(parents=True,exist_ok=True)
                file.write_bytes(png_header()+stem.encode())

            for key,(scene,stem,*_) in RENDER_SHOTS.items():
                render(f"{scene}/{stem}")
                for suite,variants in RENDERERS.items():
                    if suite=="mobile" and key not in ("opening","entry","reflection"):
                        continue
                    for mode in variants:
                        render(f"{scene}/{mode}/{stem}")

            out = root/"combined"
            # A missing path render must not be replaced by a real-time frame.
            with self.assertRaises(FileNotFoundError):
                compare_renderers(out,["rays"],root)
            self.assertFalse(out.exists())
            render("Shore/RayTracing/Dive/NoView/FilmFrame0/Path96")
            render("Shore/RayTracing/Breakers/FilmFrame248/Path96")
            page = compare_renderers(out,list(RENDERERS),root)
            def load_views(path):
                data = path.read_text(encoding="utf-8").split('id="config" type="application/json">')[1]
                return {v["key"]:v for v in json.loads(data.split("</script>")[0])["views"]}

            views = load_views(page)
            self.assertEqual(set(views),{"opening","entry","reflection","crest","sunset","creek","wake"})
            self.assertEqual(len(views["opening"]["modes"]),10)
            self.assertIn("opening-path",views["opening"]["modes"])
            self.assertNotIn("entry-path",views["entry"]["modes"])
            self.assertEqual(len(views["reflection"]["modes"]),9)
            self.assertNotIn("reflection-path",views["reflection"]["modes"])
            self.assertEqual(len(views["crest"]["modes"]),4)
            self.assertEqual(len(views["wake"]["modes"]),3)
            inputs = json.loads((out/"inputs.json").read_text(encoding="utf-8"))
            self.assertEqual(inputs["opening-MobilePreview.png"]["source"],
                             "Shore/MobilePreview/Dive/Samples/Frame0000.png")
            self.assertEqual(inputs["reflection-MobilePreview-Forward-Distortion.png"]["source"],
                             "Shore/MobilePreview/Forward/Distortion/Dive/Samples/Frame0150.png")
            self.assertEqual(inputs["wake-Packaged.png"]["source"],
                             "Survey/Packaged/Frame90/Clip120/Frame0090.png")
            self.assertEqual(inputs["crest-path.png"]["source"],
                             "Shore/RayTracing/Breakers/FilmFrame248/Path96.png")
            for v in views.values():
                for stem in (v["file"],*v["modes"]):
                    self.assertTrue((out/(stem+".png")).is_file())
            with self.assertRaises(FileExistsError):
                compare_renderers(out,["vulkan"],root)
            mobile = compare_renderers(root/"cpu",["mobile"],root)
            self.assertEqual(set(load_views(mobile)),{"opening","entry","reflection"})

    def test_subcentimetre_waterline(self):
        control = bytes(320*180*3)
        def line(i):
            return waterline_row(control,bytes(320*i*3)+bytes([70])*320*(180-i)*3)
        self.assertEqual(check_precision(line(102),line(103))["shift_rows"],1)
        for x,y in [(102,118),(102,99),(87,87)]:
            with self.assertRaisesRegex(ValueError,"Waterline"):
                check_precision(line(x),line(y))
        with self.assertRaises(ValueError):
            waterline_row(control,control)

    def test_motion_and_waterline(self):
        # A large and lasting change during a dive should pass. A flash,
        # blank frame or repeated section from the encoder should fail.
        data = [bytes([i+30+(50 if i >= 60 else 0)]) for i in range(LENGTH)]
        check_film(shot(data))
        for damage in ([bytes([0])], [bytes([222])], [data[32]]*6):
            broken = data.copy()
            broken[32:32+len(damage)] = damage
            with self.assertRaises(ValueError):
                check_film(shot(broken))
        with self.assertRaises(ValueError):
            shot(data[:-1])

    def test_reef_alignment(self):
        def stone(edge):
            return b"".join(bytes((69, 105, 117 if edge-10 <= y < edge else 103))*320 for y in range(180))
        self.assertEqual(check_scale(stone(130), stone(129)), dict(half=130, full=129, row_pixels=6))
        for a, b in ((119, 135), (119, 119), (128, 132)):
            with self.assertRaisesRegex(ValueError, "moved"):
                check_scale(stone(a), stone(b))
        with self.assertRaisesRegex(ValueError, "find"):
            check_scale(bytes(320*180*3), stone(130))

    def test_ripple_contrast_and_repetition(self):
        flat = [bytes([128] * 256)] * 192
        grid = [bytes(128 + round(3 * math.cos(.35*x-.27*y) + 3 * math.sin(.29*x+.43*y))
                      for x in range(256)) for y in range(192)]
        rng = random.Random(241)
        varied = [bytes(128 + rng.randrange(-5,6) for _ in range(256)) for _ in range(192)]
        with self.assertRaisesRegex(ValueError, "contrast"):
            check_ripples([ripple_stats(flat,0)])
        with self.assertRaisesRegex(ValueError, "Repeated"):
            check_ripples([ripple_stats(grid,0)])
        self.assertLess(check_ripples([ripple_stats(varied,0)])["correlation"], .15)

    def test_diamonds_behind_the_breaker(self):
        # The crest flattens a reflection vertically. Its diagonals repeat
        # 40 pixels across and 20 down, beyond the fine ripple check.
        grid = [bytes(128+round(9*math.cos(math.pi*x/40)*math.cos(math.pi*y/20))
                      for x in range(562)) for y in range(186)]
        diamonds = crest_stats(grid)
        self.assertAlmostEqual(diamonds["crossed"],1)
        noise = random.Random(96)
        natural = crest_stats([bytes(noise.randrange(111,146) for x in range(562)) for y in range(186)])
        self.assertLess(natural["peak"],.15)
        series = {n:dict(natural,contrast=9+n%5) for n in CREST_FRAMES}
        self.assertGreater(check_reflected_crest(series)["median_contrast_change"],.5)
        with self.assertRaisesRegex(ValueError,"consecutive"):
            check_reflected_crest({248:diamonds})
        for sample in (diamonds,dict(natural,contrast=4),dict(natural,contrast=24),
                       dict(natural,peak=.69),dict(natural,peak=.55,crossed=.55)):
            with self.assertRaises(ValueError):
                check_reflected_crest({**series,270:sample})
        for patch in (dict(peak=.53),dict(peak=.44,crossed=.41),dict(contrast=9),dict(contrast=7)):
            with self.assertRaises(ValueError):
                check_reflected_crest({n:dict(s,**patch) for n,s in series.items()})

    def test_inlet_daylight(self):
        offshore = {n:dict(peak=.37,crossed=.2,contrast=5+n%5*.2) for n in INLET_FRAMES}
        self.assertEqual(check_reflected_crest(offshore,inlet=True)["contrast"],5.4)
        for patch in (dict(contrast=2),dict(peak=.7),dict(peak=.6,crossed=.55)):
            with self.assertRaises(ValueError):
                check_reflected_crest({**offshore,91:dict(offshore[91],**patch)},inlet=True)
        with self.assertRaisesRegex(ValueError,"static"):
            check_reflected_crest({n:offshore[0] for n in INLET_FRAMES},inlet=True)
        with self.assertRaisesRegex(ValueError,"consecutive"):
            check_reflected_crest({n:offshore[n] for n in INLET_FRAMES[1:]},inlet=True)

    def test_foam_stretch_and_motion(self):
        self.assertTrue(set(FACE_FRAMES).issubset(CREST_FRAMES))
        rng = random.Random(82)
        # A diagonal strip shifts four columns over eight rows. Check
        # sideways stretch too, and a moving patch of uncorrelated bubbles.
        line = bytes(rng.randrange(117,140) for i in range(1024))
        down = [line[y//2:y//2+660] for y in range(354)]
        across = [bytes([c])*660 for c in line[:354]]
        for rows,axis in ((down,"down"),(across,"across")):
            stretched = face_bands(rows,250)
            self.assertEqual(stretched[axis],1)
            with self.assertRaisesRegex(ValueError,"Stretched"):
                check_face(stretched,"synthetic")
        rows = [bytes(rng.randrange(117,140) for x in range(660)) for y in range(354)]
        previous = [row[-6:]+row[:-6] for row in rows]
        with self.assertRaisesRegex(ValueError,"outside"):
            face_bands(rows,247,previous)
        shifted = face_bands(rows,269,previous)
        self.assertEqual(shifted["tracking"],1)
        self.assertLess(max(shifted["down"],shifted["across"]),.15)
        series = {n:dict(shifted,tracking=.41) for n in FACE_FRAMES}
        self.assertEqual(check_faces(series)["tracking"],.41)
        self.assertEqual(list(FACE_FRAMES),list(range(248,270)))
        with self.assertRaisesRegex(ValueError,"unbroken"):
            check_faces({n:s for n,s in series.items() if n!=258})
        for key,value in (("down",.26),("across",.26),("contrast",2),("contrast",20),("tracking",1)):
            with self.assertRaises(ValueError):
                check_faces({**series,266:dict(shifted,**{key:value})})
        for key,value in (("down",.17),("contrast",4),("tracking",.1),("tracking",.92)):
            with self.assertRaises(ValueError):
                check_faces({n:dict(s,**{key:value}) for n,s in series.items()})
        path = dict(shifted,contrast=17)
        check_face(path,"bright",traced=True)
        with self.assertRaisesRegex(ValueError,"detail"):
            check_face(shifted,"too dark",traced=True)

    def test_capture_size_before_measurement(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/"frame.png"
            for height in (720,1080,1440,2160):
                path.write_bytes(png_header(height*16//9,height))
                require_native_frame(path,height=height)
                if height!=1080:
                    with self.assertRaisesRegex(ValueError,"1080p"):
                        require_native_frame(path)
                path.write_bytes(png_header(height,height))
                with self.assertRaisesRegex(ValueError,f"{height}p"):
                    require_native_frame(path,height=height)

    def test_dark_strip_below_the_wave(self):
        # A diagonal band starts two dozen pixels below the crest.
        width = 1024
        def shot(depth, columns=width):
            return trough_sample(bytes(
                68+(y%3) if x<columns and 0<=y-24-x//128<depth else 106+17*(1-2*(y%2))
                for y in range(80) for x in range(width)), width)

        self.assertEqual(shot(26)["columns"],width)
        with self.assertRaisesRegex(ValueError,"Dark strip"):
            check_trough(shot(26),83)
        for data,count in ((shot(16),0),(shot(17,32),32),(shot(17,31),0),(shot(0),0)):
            self.assertEqual(check_trough(data,83)["columns"],count)
        # The same strip must be found in darker water, and ripple lobes ignored.
        def dimmed(lobes=False):
            return trough_sample(bytes(
                58+(y%3) if (x//24%3==0 if lobes else True) and 0<=y-24-x//128<26 else 90+14*(1-2*(y%2))
                for y in range(80) for x in range(width)), width)
        self.assertEqual(dimmed()["columns"],width)
        self.assertEqual(dimmed(lobes=True)["columns"],0)
        # Glints can interrupt a real strip.
        for spacing, gap in ((20,3),(33,3),(33,8)):
            broken = trough_sample(bytes(
                68+(y%3) if x%spacing>=gap and 0<=y-24-x//128<26 else 106+17*(1-2*(y%2))
                for y in range(80) for x in range(width)),width)
            with self.subTest(spacing=spacing,gap=gap), self.assertRaisesRegex(ValueError,"Dark strip"):
                check_trough(broken,83)
        # Only frame 82 may lose the lit rock behind the wave.
        rim = dict(rows=53,column=282,contrast=7.95,trough={})
        check_vertical_edge({82:rim})
        for frame, sample in ((82,dict(rim,contrast=5)),(83,rim),(82,dict(rows=53,column=282,contrast=7.95))):
            with self.assertRaisesRegex(ValueError,"ledge contrast"):
                check_vertical_edge({frame:sample})
        for value in (99,135):
            with self.assertRaisesRegex(ValueError,"detail"):
                check_trough(trough_sample(bytes([value])*128,4),83)
        for data,width in ((b"",0),(b"",4),(bytes(103),4),(bytes(88),4)):
            with self.assertRaisesRegex(ValueError,"rectangular"):
                trough_sample(data,width)

    def test_air_gap_below_second_horizon(self):
        # A step into sand is natural. A second narrow strip of sky is not.
        w=394
        scene=bytes(172 if y<30 else 123 for y in range(60) for x in range(w))
        self.assertEqual(check_skyline(scene),0)
        for value in (75,217):
            strip=scene[:w*12]+bytes([value])*(w*6)+scene[w*18:]
            with self.assertRaisesRegex(ValueError,"Second horizon"):
                check_skyline(strip)
        with self.assertRaisesRegex(ValueError,"skyline"):
            check_skyline(scene[1:])

    def test_screenshot_edges(self):
        # The left and bottom of a dark rectangle in a crop away from the origin.
        x, y, w, h = 51, 83, 63, 55
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/"crop.png"
            path.write_bytes(png_header(991,558))
            data = bytes(70 if u>=30 and v<29 else 83 for v in range(h) for u in range(w))
            with mock.patch("check_ripples.luma",return_value=data*2):
                sample = inspect_region(path,(x,y,w,h))
            self.assertEqual(sample["darker_right"],dict(rows=29,column=x+30-7))
            self.assertEqual(sample["brighter_down"],dict(columns=w-30,row=y+29-7))
            self.assertEqual(sample["brighter_right"],dict(rows=0,column=None))
            self.assertEqual(sample["darker_down"],dict(columns=0,row=None))
            # A 12-level change falls just below the threshold.
            with mock.patch("check_ripples.luma",return_value=bytes(min(v,82) for v in data)*2):
                flat = inspect_region(path,(x,y,w,h))
            self.assertEqual(flat["darker_right"]["rows"],0)
            for region in ((-1,0,w,h),(0,0,14,h),(0,0,w,1),(930,0,w,h),(0,504,w,h)):
                with self.assertRaisesRegex(ValueError,"Region"):
                    inspect_region(path,region)

    def test_sheltered_sand(self):
        w,h = SHELF_SIZE
        def sand(count):
            return bytes(v for y in range(h) for x in range(w)
                         for v in (190,160+x//5+40*(x<count and y>40+x/3),250))

        limit = shelf_sample(sand(100))
        self.assertEqual(check_shelf(limit,0)["columns"],100)
        for bad in (shelf_sample(sand(101)), shelf_sample(bytes((190,175,250))*w*h), dict(limit,blue=100)):
            with self.assertRaises(ValueError):
                check_shelf(bad,24)
        with self.assertRaises(ValueError):
            shelf_sample(sand(0)[:-1])

    def test_opening_rock(self):
        # A bent edge covers the same area but crosses different columns.
        def slope(shift):
            return b"".join(bytes([64])*x+bytes([100])*(368-x) for x in
                            (100+int(row*shift) for row in range(300)))
        straight, sloped = (rim_sample(slope(rate)) for rate in (0,.33))
        self.assertEqual(straight["rows"],300)
        self.assertLess(sloped["rows"],50)
        with self.assertRaisesRegex(ValueError,"native"):
            rim_sample(slope(0)[:-1])
        series = {i:dict(sloped,face=14,reflection=30,sand=6+i*.16) for i in OPENING_FRAMES}
        self.assertEqual(check_opening(series)["worst_rows"],sloped["rows"])
        for key,v in (("rows",300),("contrast",0),("face",0),("reflection",0),("sand",0)):
            with self.assertRaises(ValueError):
                check_opening({**series,0:{**series[0],key:v}})
        for key,v in (("rows",96),("sand",6)):
            with self.assertRaises(ValueError):
                check_opening({i:{**s,key:v} for i,s in series.items()})
        mobile = {i:dict(s,contrast=7,reflection=6+.7*i) for i,s in series.items()}
        check_opening(mobile,mobile=True)
        with self.assertRaises(ValueError):
            check_opening(mobile)
        for key,v in (("rows",95),("contrast",5),("reflection",1),("sand",2)):
            with self.assertRaises(ValueError):
                check_opening({**mobile,1:dict(mobile[1],**{key:v})},mobile=True)
        for key,v in (("rows",70),("reflection",8)):
            with self.assertRaises(ValueError):
                check_opening({i:dict(s,**{key:v}) for i,s in mobile.items()},mobile=True)
        del series[0]
        with self.assertRaises(ValueError):
            check_opening(series)

    def test_rock_and_broken_shadow(self):
        sand, rock = bytes([106]*9), bytes([38]*9)
        shelf = bytes([77]*3+[101]*6)
        self.assertAlmostEqual(check_ledge(sand,shelf,rock)["dark_fraction"], .333)
        bright = [bytes(round(v*1.1) for v in p) for p in (sand,shelf,rock)]
        self.assertAlmostEqual(check_ledge(*bright)["dark_fraction"], .333)
        for bad, face in ((shelf,sand), (bytes([110,80,80]*3),rock),
                          (bytes([112,93,117]*3),rock), (bytes([88,90,86]*3),rock)):
            with self.assertRaisesRegex(ValueError,"ledge shadow"):
                check_ledge(sand,bad,face)

    def test_seabed_and_bank(self):
        sand = bytes(86+round(4*math.sin(x*.4)+4*math.sin(y*.4)) for y in range(64) for x in range(64))
        self.assertAlmostEqual(check_seabed(sand,64)["gradient_ratio"],1)
        streaks = bytes(86+round(5*math.sin(x*.4)) for _ in range(64) for x in range(64))
        for bad in (streaks, bytes([90]*4096),sand[1:]):
            with self.assertRaises(ValueError):
                check_seabed(bad,64)
        rng = random.Random(321)
        bank = bytes(80+x//2+rng.randrange(-3,4) for _ in range(64) for x in range(64))
        self.assertLess(check_bank(bank,64)["residual"],3)
        for bad in (bytes([87]*4096),bytes(v-53 for v in bank),
                    bytes(v+rng.randrange(-14,15) for v in bank)):
            with self.assertRaisesRegex(ValueError,"far-bank"):
                check_bank(bad,64)

    def test_ripples_across_a_moving_crest(self):
        samples = {i:[dict(rms=7,peak=.24)]*3 for i in SUNSET_FRAMES}
        samples[479] = [dict(rms=20,peak=.33)]*3
        self.assertAlmostEqual(check_sunset(samples)["correlation"], .258)
        with self.assertRaisesRegex(ValueError,"Missing"):
            check_sunset({459:samples[459]})
        with self.assertRaisesRegex(ValueError,"contrast"):
            check_sunset({**samples,464:[dict(rms=.8,peak=.07)]*3})
        with self.assertRaisesRegex(ValueError,"Repeated ripple"):
            check_sunset({**samples,469:[dict(rms=8,peak=.49)]*3})
        with self.assertRaisesRegex(ValueError,"across sunset"):
            check_sunset({i:[dict(rms=8,peak=.33)]*3 for i in samples})

    def test_waterline_sequence(self):
        def clip(contrast=2.6, peak=.2, change=.15):
            return {i:[dict(rms=contrast+change*(i%2),peak=peak)]*3 for i in CROSSING_FRAMES}
        valid = clip()
        self.assertEqual(check_crossing(valid)["median_contrast_change"], .15)
        for reason, bad in [("contrast",clip(1.4)), ("Repeated",clip(peak=.25)),
                            ("frozen",clip(change=0)), ("Missing",{343:valid[343]}),
                            ("Frame 356", {**valid,356:clip(peak=.4)[356]})]:
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError,reason):
                check_crossing(bad)

    def test_glints(self):
        ramp = bytes(x*4 for x in range(64)) * 64
        self.assertEqual(glints(ramp,64)["peak_fraction"],0)
        noisy = bytearray(ramp)
        noisy[::7] = bytes([0]) * len(noisy[::7])
        for invalid in (noisy, bytes(64*64)):
            with self.assertRaisesRegex(ValueError, "reflection detail"):
                glints(invalid,64)

    def test_creek_refraction(self):
        def rock(level):
            # The water and rock differ in color at nearly constant brightness.
            return b"".join(bytes((55,90,91) if y<level(x) else (74,81,87))
                            for y in range(64) for x in range(128))
        flat = creek_stone(rock(lambda x:32))
        self.assertEqual(flat["columns"],128)
        with self.assertRaisesRegex(ValueError,"Flat cut"):
            check_stone(flat,"flat")
        tilted = check_stone(creek_stone(rock(lambda x:12+x//3)),"sloped")
        self.assertLess(tilted["columns"],16)
        with self.assertRaisesRegex(ValueError,"visibility"):
            check_stone(creek_stone(bytes([55,90,91])*(128*64)),"empty")
        with self.assertRaisesRegex(ValueError,"native"):
            creek_stone(bytes(13))
        frames = {n:dict(tilted,change=2) for n in CREEK_FRAMES}
        self.assertEqual(check_creek(frames)["worst_columns"],tilted["columns"])
        with self.assertRaisesRegex(ValueError,"first shot"):
            check_creek({0:tilted})
        with self.assertRaisesRegex(ValueError,"Flat cut"):
            check_creek({**frames,16:flat})
        with self.assertRaisesRegex(ValueError,"Persistent"):
            check_creek({n:dict(s,columns=77) for n,s in frames.items()})
        for change in (0,25):
            with self.assertRaisesRegex(ValueError,"flickering"):
                check_creek({**frames,17:dict(tilted,change=change)})

    def test_shallow_sand(self):
        frame = bytearray([105,150,185])*(320*180)
        # A bright sky above the water is outside the submerged sand patch.
        frame[:320*80*3] = bytes([230])*(320*80*3)
        self.assertEqual(check_shallow_sand(frame),0)
        for y in range(101,123,3):
            for x in range(171,218,3):
                start = (y*320+x)*3
                frame[start:start+3] = bytes([220])*3
        with self.assertRaisesRegex(ValueError,"submerged sand glare"):
            check_shallow_sand(frame)

    def test_missing_water(self):
        sand = bytes([150, 118, 78]) * 100
        water = bytes([108, 147, 138]) * 100
        self.assertEqual(check_water(sand + water, "day"), .5)
        with self.assertRaisesRegex(ValueError, "missing water"):
            check_water(sand, "day")

    def test_deck_lighting(self):
        lit = bytearray([200] * (320*180*3))
        self.assertEqual(check_deck(lit, "control"), {"bright": 46*19, "dark": 0})
        for value in (5, 145):
            for row in range(71, 89):
                start = (row*320 + 93)*3
                lit[start:start+46*3] = bytes([value] * (46*3))
            with self.assertRaisesRegex(ValueError, "deck lighting"):
                check_deck(lit, "unlit")

    def test_window_and_nearest_rank(self):
        names = ("GPU/OpenWaterSolver", "GPU/OpenWaterSurface", "GPU/SingleLayerWaterDepthPrepass",
                 "GPU/SingleLayerWater", "GPU/LumenReflections", "GPU/NaniteVisBuffer", "GPU/NaniteBasePass", "GPU/ShadowDepths",
                 "GPU/ShadowProjection", "GPU/Postprocessing", "GPUTime", "FrameTime", "GameThreadTime",
                 "RenderThreadTime", "RHIThreadTime", "GPU/OpenWaterMeter")
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "frames.csv"
            with path.open("w", newline="", encoding="utf-8-sig") as stream:
                writer = csv.writer(stream)
                writer.writerow(names)
                for index in range(339):
                    writer.writerow([index] * (len(names)-1)+[index if index%8==0 else 0])
            with self.assertRaisesRegex(RuntimeError, "Short capture"):
                profile(path, 384)
            with path.open("a", newline="") as stream:
                csv.writer(stream).writerow([339] * (len(names)-1)+[0])
            with self.assertRaisesRegex(RuntimeError, "OpenWaterCaustics"):
                profile(path, 384, projected=True)
            with self.assertRaisesRegex(RuntimeError, "OpenWaterBreakers"):
                profile(path,384,breakers=True)
            with self.assertRaisesRegex(RuntimeError, "OpenWaterDepth"):
                profile(path,384,layer=True)
            summary = profile(path, 384)
            self.assertEqual(summary["sample_frames"], 240)
            self.assertEqual(summary["milliseconds"]["GPUTime"], {"median":219.5,"p95":327})
            self.assertEqual(summary["milliseconds"]["GameThreadTime"], {"median":219.5,"p95":327})
            self.assertEqual(summary["milliseconds"]["GPU/OpenWaterMeter"], {"median":220,"p95":328,"active_frames":30})
            with self.assertRaisesRegex(RuntimeError,"Buoyancy"):
                profile(path,384,buoy=True)
            with path.open("w",newline="") as stream:
                writer = csv.writer(stream)
                writer.writerow([*names,"OpenWater/GameThread/Buoyancy","GPU/OpenWaterProbes","GPU/OpenWaterBreakers","GPU/Translucency","GPU/TranslucentLighting","GPU/Prepass","GPU/Basepass"])
                for index in range(340):
                    writer.writerow([1]*len(names)+[.012,.008 if index%3==0 else 0,.019,.023,.027,.12,.32])
            times = profile(path,384,buoy=True,breakers=True)["milliseconds"]
            self.assertEqual(times["GPU/OpenWaterBreakers"]["median"],.019)
            self.assertEqual(times["GPU/Prepass"]["median"],.12)
            self.assertEqual(times["GPU/Basepass"]["median"],.32)
            self.assertEqual(times["GPU/Translucency"]["median"],.023)
            self.assertEqual(times["GPU/TranslucentLighting"]["median"],.027)
            self.assertEqual(times["GPU/OpenWaterProbes"], {"median":.008,"p95":.008,"active_frames":80})
            self.assertEqual(times["OpenWater/GameThread/Buoyancy"]["median"],.012)

    def test_mobile_path_metadata(self):
        trace = """LogInit: Engine Version: 5.9.0
LogRHI: Name: GPU
LogRHI: Driver Version: 1
LogRHI: RHI D3D11 with Feature Level ES3_1 is supported and will be used.
WaterLab: View Creek 1920 x 1080, camera=0, optics=0
WaterLab: Profile scheduled=12.166666 seconds=12.166665 slots=0
WaterLab: Portable active=1 gpu=0 resident=0 seconds=3.0
WaterLab: r.ScreenPercentage=100
WaterLab: r.DynamicRes.OperationMode=0
WaterLab: r.Mobile.ScreenSpaceReflections.Intensity=-1
WaterLab: Mobile deferred=1 fetch=0 fallback=1 hdr=1
"""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/"mobile.log"
            def read(body):
                path.write_text(body,encoding="utf-8")
                return {"settings":metadata(path),"milliseconds":{}}
            base = read(trace)
            camera = trace.replace("fallback=1","fallback=0")+"WaterLab: Mobile SSR camera roughness=0.350\n"
            full = read(camera+"WaterLab: r.SSR.MaxRoughness=-1\n")
            enabled = trace+"WaterLab: Mobile distortion enabled=1 active=1"
            self.assertTrue(read(enabled)["settings"]["mobile"]["distortion"])
            with self.assertRaisesRegex(ValueError,"Unexpected mobile distortion"):
                read(enabled.replace("fallback=1","fallback=0"))
            mobile = full["settings"]["mobile"]
            self.assertTrue(mobile["deferred"])
            self.assertFalse(mobile["water_fallback"])
            self.assertFalse(mobile["framebuffer_fetch"])
            self.assertEqual(mobile["r.Mobile.ScreenSpaceReflections.Intensity"],-1.)
            self.assertEqual(mobile["r.SSR.MaxRoughness"],-1.)
            self.assertEqual(mobile["camera_ssr_roughness"],.35)
            with self.assertRaisesRegex(ValueError,"Mixed settings"):
                combine([full,read(camera+"WaterLab: r.SSR.MaxRoughness=0.6\n")])
            with self.assertRaisesRegex(ValueError,"Mixed settings"):
                combine([base,full])
            with self.assertRaisesRegex(ValueError,"Mobile"):
                read(trace.replace("Mobile deferred=", "Missing="))

    def test_grid_dimensions_in_timings(self):
        grid="WaterLab: Grid 384 x 160, cell 0.062500 m"
        self.assertEqual(grid_height(grid,384),160)
        for invalid in ("",grid.replace("160","23"),grid.replace("160","1025"),
                        grid.replace("384","383"),grid.replace(".062500",".125000")):
            with self.assertRaisesRegex(ValueError,"dimensions"):
                grid_height(invalid,384)

    def test_cpu_profile(self):
        integration="OpenWater/GameThread/CPUIntegration"
        refresh="OpenWater/GameThread/CPURefresh"
        coast="WaterLab/GameThread/Coast"
        names=(integration,refresh,"FrameTime","GameThreadTime","RenderThreadTime","GPUTime","GPU/MobileSceneRender")
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/"mobile.csv"

            def capture(columns):
                with path.open("w",newline="") as stream:
                    writer=csv.writer(stream)
                    writer.writerow(columns)
                    for i in range(340):
                        writer.writerow([i/1000]+[.08]*(len(columns)-1))

            capture(names)
            with self.assertRaisesRegex(RuntimeError,"Coast"):
                profile(path,96,portable=True,mobile=True,coast=True)
            with self.assertRaisesRegex(RuntimeError,"SingleLayerWater"):
                profile(path,64,portable=True)
            capture((*names,coast,"OpenWater/GameThread/Buoyancy",
                     "OpenWater/GameThread/CPUFoam","OpenWater/GameThread/CPUUpload","OpenWater/GameThread/CPUBreakerUpload"))
            data=profile(path,96,portable=True,coast=True,mobile=True,buoy=True,breakers=True)
            self.assertEqual(data["height"],72)
            self.assertEqual(data["milliseconds"][integration],{"median":.2195,"p95":.327})
            self.assertEqual(data["milliseconds"][coast]["median"],.08)
            self.assertNotIn("GPU/OpenWaterProbes",data["milliseconds"])
            self.assertNotIn("GPU/OpenWaterBreakers",data["milliseconds"])
            self.assertEqual(data["milliseconds"]["OpenWater/GameThread/CPUBreakerUpload"]["median"],.08)
            self.assertEqual(data["milliseconds"]["OpenWater/GameThread/CPUUpload"]["median"],.08)
            distortion="OpenWater/GameThread/CPUDistortion"
            with self.assertRaisesRegex(RuntimeError,"CPUDistortion"):
                profile(path,96,portable=True,mobile=True,distortion=True)
            capture((*names,distortion))
            data=profile(path,96,portable=True,mobile=True,distortion=True)
            self.assertEqual(data["milliseconds"][distortion]["median"],.08)
            underwater="OpenWater/GameThread/CPUUnderwater"
            with self.assertRaisesRegex(RuntimeError,"CPUUnderwater"):
                profile(path,96,portable=True,mobile=True,underwater=True)
            capture((*names,distortion,underwater))
            both=profile(path,96,portable=True,mobile=True,distortion=True,underwater=True)["milliseconds"]
            self.assertIn(underwater,both)
            self.assertIn(distortion,both)
            capture((*names,underwater))
            view=profile(path,96,portable=True,mobile=True,underwater=True)
            self.assertEqual(view["milliseconds"][underwater]["median"],.08)
            self.assertNotIn(distortion,view["milliseconds"])
            capture(names[1:])
            with self.assertRaisesRegex(RuntimeError,"CPUIntegration"):
                profile(path,64,portable=True,mobile=True)

    def test_stereo_mode(self):
        launch = "LogInit: Command Line: -game -emulatestereo -Windowed\n"
        xr = "LogInit: XR: Instanced Stereo Rendering is Enabled\n"
        self.assertIsNone(stereo_mode(xr))
        self.assertEqual(stereo_mode(launch+xr),"Instanced")
        self.assertEqual(stereo_mode(launch+xr.replace("Enabled","Disabled")),"Separate")
        layer = launch+xr+"WaterLab: Transmission Layer active=1\n"
        copy = "OpenWater: stereo depth 1920 x 1080 instanced=1"
        self.assertEqual(stereo_mode(layer+copy),"Instanced")
        for invalid in (launch,layer,layer+copy.replace("instanced=1","instanced=0")):
            with self.assertRaises(ValueError):
                stereo_mode(invalid)

    def test_matched_runs(self):
        normal = {"settings":{"scene":"Shore","output":[2560,1440]},
                  "milliseconds":{"GPUTime":{"median":4.2,"p95":5.4}}}
        slow = copy.deepcopy(normal)
        slow["milliseconds"]["GPUTime"] = {"median":12,"p95":16}
        series = combine([normal, slow, normal])
        self.assertEqual(series["milliseconds"], normal["milliseconds"])
        self.assertEqual(len(series["per_run_milliseconds"]), 3)
        self.assertEqual(compare(normal, slow)["GPUTime"]["median"], 185.71)
        self.assertEqual(compare(series, series)["GPUTime"]["p95"], 0)
        with self.assertRaisesRegex(ValueError, "aggregated"):
            combine([series, series])
        slow["settings"]["output"][1] = 1080
        with self.assertRaisesRegex(ValueError, "Mixed settings"):
            combine([normal, slow])
        with self.assertRaisesRegex(ValueError, "Mixed settings"):
            compare(normal, slow)
        with self.assertRaisesRegex(ValueError, "passes differ"):
            combine([normal, dict(normal,milliseconds={})])

    def test_shore_history(self):
        events = []
        for index in range(1,111):
            front = 18 if index%25 < 12 else 16
            events.append(f"WaterLab: Swash scheduled={index/5} seconds={index/5} front={front} relativeError=0")
        log = "\n".join(events)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "swash.log"
            for encoding in ("utf-8-sig", "utf-16"):
                path.write_bytes(log.encode(encoding))
                rows = samples(read_log(path))
                self.assertEqual(analyse(rows)["cycles"], 4)
        with self.assertRaisesRegex(ValueError, "Invalid probe"):
            samples(log.replace("front=18","front=nan"))
        with self.assertRaisesRegex(ValueError, "unordered"):
            analyse(rows[:5] + rows[10:])

    def test_shoreline_contrast(self):
        smooth = bytes(range(100,180))*50
        self.assertEqual(wet_edge(smooth,80)["sharp"], 0)
        for bad in (bytes([135])*4000, bytes([100,154])*2000, smooth[:-1]):
            with self.assertRaises(ValueError):
                wet_edge(bad,80)

    def test_sunset_wave_coverage(self):
        def bank(top,bottom):
            return bytes(round(top+(bottom-top)*y/127) for y in range(128) for x in range(80))
        first = bank(176,110)
        runup = bank(213,96)
        result = wet_pair(first,runup,80)
        self.assertGreater(result["reflection_gain"],20)
        for bad in (first, bank(195,94),bank(238,124),bytes([98,168])*5120,runup[:-80]):
            with self.assertRaises(ValueError):
                wet_pair(first,bad,80)
        with self.assertRaises(ValueError):
            wet_pair(runup,first,80)

    def test_moving_rock_edge(self):
        crown=dict(contrast=62,residual=7)
        channel=dict(contrast=23,residual=6,peak_fraction=.015)
        samples = {i:dict(edge=40 if i in EXPOSED else 2,contrast=25,change=3,crown=crown,channel=channel,fragments=2)
                   for i in (*EXPOSED,*COVERED)}
        self.assertEqual(check_rock_motion(samples,True)["covered"],2)
        desktop={i:dict(s,change=8) for i,s in samples.items()}
        desktop[210]["change"]=11
        self.assertEqual(check_rock_motion(desktop,True,desktop=True)["max_change"],11)
        with self.assertRaisesRegex(ValueError,"abrupt"):
            check_rock_motion(desktop,True)
        for jump in (1,14):
            with self.assertRaisesRegex(ValueError,"abrupt"):
                check_rock_motion({**desktop,210:dict(desktop[210],change=jump)},True,desktop=True)
        with self.assertRaisesRegex(ValueError,"abrupt"):
            check_rock_motion({**samples,210:dict(samples[210],change=7)},True)
        for frame,change in ((210,dict(edge=11)),(217,dict(change=0)),(215,dict(change=20)),(211,dict(contrast=1))):
            with self.assertRaises(ValueError):
                check_rock_motion({**samples,frame:{**samples[frame],**change}},True)
        with self.assertRaisesRegex(ValueError,"Missing"):
            check_rock_motion({},True)
        with self.assertRaisesRegex(ValueError,"exposed"):
            check_rock_motion({i:dict(v,edge=1) for i,v in samples.items()},True)
        for bad in (dict(crown,residual=1.9),dict(crown,residual=19),dict(crown,contrast=10)):
            with self.assertRaisesRegex(ValueError,"dry rock"):
                check_rock_motion({**samples,188:dict(samples[188],crown=bad)},True)
        for bad in (dict(channel,contrast=15),dict(channel,residual=2),dict(channel,peak_fraction=.034)):
            with self.assertRaisesRegex(ValueError,"behind the rock"):
                check_rock_motion({i:dict(s,channel=bad) for i,s in samples.items()},True)
        with self.assertRaisesRegex(ValueError,"Speckled"):
            check_rock_motion({**samples,211:dict(samples[211],channel=dict(channel,peak_fraction=.12))},True)
        with self.assertRaisesRegex(ValueError,"fragments"):
            check_rock_motion({**samples,217:dict(samples[217],fragments=94)},True)
        with self.assertRaisesRegex(ValueError,"fragments"):
            check_rock_motion({i:dict(v,fragments=14) for i,v in samples.items()},True)
        simple = {i:dict(v,edge=10) if i in COVERED else v for i,v in samples.items()}
        self.assertEqual(check_rock_motion(simple,False)["peak"],10)
        with self.assertRaisesRegex(ValueError,"submerged"):
            check_rock_motion(simple,True)

    def test_submerged_rock_edge(self):
        def cliff(wobble=0):
            return bytes(84 if x<160+round(y*18/64)+round(wobble*math.sin(.6*y)) else 136
                         for y in range(64) for x in range(350))
        rock = cliff()
        self.assertEqual(straight_edge(rock,350),52)
        self.assertEqual(straight_edge(rock[::-1],350),52)
        # Only the vertical line spans all 64 rows in this narrow crop.
        self.assertEqual(straight_edge(bytes([13,21,90])*64,3),77)
        # No cross-row derivative even at the end of a row.
        self.assertEqual(straight_edge(bytes(x//2 for x in range(350))*64,350),1)
        with self.assertRaises(ValueError):
            straight_edge(rock[:-1],350)
        simple = dict(rock=rock,sand=bytes([160]*40),island=bytes([50]*80),mirror=bytes([180]*360*28))
        full = dict(simple,rock=cliff(28),mirror=bytes(105+x//5 for x in range(360))*28)
        result = inspect_water(simple,full)
        self.assertEqual(result["full_edge"],0)
        self.assertEqual(result["reflection_gain"],-39.5)
        for sky,base in ((100,105),(119,55),(176,169),(245,161)):
            with self.assertRaisesRegex(ValueError,"reflection"):
                inspect_water(dict(simple,mirror=bytes([sky])*360*28),
                              dict(full,mirror=bytes(base+x//5 for x in range(360))*28))
        with self.assertRaisesRegex(ValueError,"straight"):
            inspect_water(simple,dict(full,rock=rock))
        with self.assertRaisesRegex(ValueError,"localized"):
            inspect_water(simple,dict(full,sand=bytes(40)))
        with self.assertRaisesRegex(ValueError,"reflection"):
            inspect_water(simple,dict(full,mirror=simple["mirror"]))
        layer = inspect_water(simple,dict(full,mirror=simple["mirror"]),distortion=True)
        self.assertEqual(layer["control_edge"],52)
        with self.assertRaisesRegex(ValueError,"distant sea"):
            inspect_water(simple,full,distortion=True)

    def test_portable_coast(self):
        def frame():
            return bytearray([174,195,155]*320*180)

        def fill(image, x, y, w, h, color):
            for j in range(h):
                for i in range(w):
                    start = 3*((y+j)*320+x+i)
                    image[start:start+3] = bytes(color(i+w*j))

        shore,inlet = frame(),frame()
        fill(shore,104,121,40,24,lambda i: (155,135,104))
        fill(inlet,165,35,69,17,lambda i: (65,100+(i%12),127))
        fill(inlet,141,111,46,45,lambda i: (255,)*3 if i%23==0 else (95,112,110))
        fill(inlet,156,89,27,13,lambda i: (255,)*3 if i%6==0 else (85,113,121))
        self.assertEqual(coast_metrics(shore,inlet)["sand_drop"],60)
        with self.assertRaisesRegex(ValueError,"sand"):
            coast_metrics(frame(),inlet)
        with self.assertRaisesRegex(ValueError,"offshore"):
            coast_metrics(shore,frame())
        for period in (4,120):
            wrong = inlet.copy()
            fill(wrong,141,111,46,45,lambda i: (255,)*3 if i%period==0 else (19,120,140))
            if period==120:
                fill(wrong,156,89,27,13,lambda i: (80,99,124))
            with self.assertRaisesRegex(ValueError,"whitewater"):
                coast_metrics(shore,wrong)

    def test_inlet_surge(self):
        frames={n:dict(impact=i*.004,current=.022,change=3) for i,n in enumerate(IMPACT_FRAMES)}
        result=check_impact(frames)
        self.assertEqual(result["impact"],.07)
        for bad in (dict(impact=.08),dict(current=.05),dict(current=0)):
            with self.assertRaises(ValueError):
                check_impact({n:{**s,**bad} for n,s in frames.items()})
        for change in (0,18):
            with self.assertRaisesRegex(ValueError,"surge"):
                check_impact({**frames,485:dict(frames[485],change=change)})
        frames.pop(486)
        with self.assertRaisesRegex(ValueError,"Missing"):
            check_impact(frames)

    def test_portable_launch(self):
        def paint(frame,rect,fill):
            x,y,w,h=rect
            for j in range(y,y+h):
                i=3*(320*j+x)
                frame[i:i+3*w]=fill*w

        ctrl=bytearray([55,130,128]*320*180)
        white=bytes([225]*3)
        paint(ctrl,(93,71,46,19),white)
        loaded=ctrl.copy()
        paint(loaded,(154,71,18,44),white)
        self.assertGreater(check_launch(loaded,ctrl)["response"],20)
        for same in (ctrl,loaded):
            with self.assertRaisesRegex(ValueError,"white wake"):
                check_launch(same,same)
        paint(loaded,(182,25,40,26),white)
        with self.assertRaisesRegex(ValueError,"localized"):
            check_launch(loaded,ctrl)
        with self.assertRaisesRegex(ValueError,"deck"):
            check_launch(bytearray(320*180*3),ctrl)

    def test_crosshatched_highlights(self):
        def ridges(angle,count):
            # Regular ridges at right angles form a grid in any orientation.
            # Three balanced directions give a control with similar contrast.
            dirs=[angle+i*math.pi/count for i in range(count)]
            pixels=bytes(round(158+30*sum(math.cos(.48*(x*math.cos(t)+y*math.sin(t))) for t in dirs))
                         for y in range(96) for x in range(96))
            return glint_axes(pixels,96)
        for angle in (0,.44,math.pi/4):
            with self.assertRaisesRegex(ValueError,"Crosshatched"):
                check_glints(ridges(angle,2),90)
            control=check_glints(ridges(angle,3),90)
            self.assertLess(control["axes"],.05)
        for bad in (glint_axes(bytes(96*96),96),dict(control,detail=22),dict(control,contrast=4)):
            with self.assertRaisesRegex(ValueError,"highlights"):
                check_glints(bad,90)
        with self.assertRaises(ValueError):
            glint_axes(bytes(17),5)
        frames={n:dict(control,change=8) for n in GLARE_FRAMES}
        check_glare(frames)
        for change in (0,32):
            with self.assertRaisesRegex(ValueError,"flickering"):
                check_glare({**frames,180:dict(control,change=change)})
        with self.assertRaisesRegex(ValueError,"Crosshatched"):
            check_glare({**frames,180:ridges(.7,2)})
        with self.assertRaisesRegex(ValueError,"Repeated"):
            check_glare({n:dict(sample,axes=.20) for n,sample in frames.items()})
        del frames[177]
        with self.assertRaises(ValueError):
            check_glare(frames)
        full={n:dict(control,change=8) for n in LAUNCH_FRAMES}
        full[100]["change"]=30
        check_glare(full,resident=True)
        for n, attrs in ((90,{"axes":.26}),(131,{"change":37}),(166,{"change":1}),(180,{"change":24})):
            with self.assertRaises(ValueError):
                check_glare({**full,n:dict(full[n],**attrs)},resident=True)
        with self.assertRaises(ValueError):
            check_glare({n:dict(s,axes=.21 if n in GLARE_FRAMES else .1) for n,s in full.items()},resident=True)

    def test_portable_shallows(self):
        def band(contrast,peak):
            return [dict(rms=contrast,peak=peak)]*3
        lit,off=band(3.4,.134),band(.88,.083)
        self.assertEqual(check_shallows(lit,off)["control"]["contrast"],.88)
        for on,control in ((off,off),(lit,lit),(band(2.18,.472),off)):
            with self.assertRaises(ValueError):
                check_shallows(on,control)

    def test_cpu_shading(self):
        def changed(delta, rgb):
            return dict(mean_abs_difference=dict(water=delta,land=.2), mean_water_rgb=rgb)
        report = dict(Clear=dict(mean_water_rgb=[90,135,142],contrast=26),
                      Ripple=changed(1.4,[90,135,142]), Tannins=changed(18,[120,99,69]),
                      Coffee=changed(50,[60,29,10]))
        check_portable(report)
        with self.assertRaisesRegex(ValueError, "pulse"):
            check_portable(dict(report, Ripple=changed(0, [90,135,142])))
        with self.assertRaisesRegex(ValueError, "optical"):
            check_portable(dict(report, Tannins=changed(0, [90,135,142])))
        lighting = changed(24, [135,80,52])
        lighting["mean_abs_difference"]["land"] = 18
        with self.assertRaisesRegex(ValueError, "optical"):
            check_portable(dict(report, Tannins=lighting))

    def test_projected_light_on_both_sides_of_the_wake(self):
        def frame(left=1,right=1,tint=0,wake=0,land=0):
            data={"water":bytes((120+wake,144,159)), "land":bytes([90+land])*3}
            for key,amplitude in zip(SURVEY_BEDS,(left,right)):
                _,_,width,height=SURVEY_BEDS[key]
                data[key]=b"".join(bytes([110+tint+(1 if y%2 else -1)*amplitude])*(3*width)
                                    for y in range(height))
            return data
        base=frame()
        def compare(projected,repeat):
            report={key:image_metrics(base,img) for key,img in
                    (("Lumen",base),("Clear",repeat),("Caustics",projected))}
            return projected_response("Survey",report)
        # The repeat can differ in the wake while the sand stays unchanged.
        self.assertTrue(compare(frame(5,6),frame(wake=30)))
        self.assertFalse(compare(frame(wake=40),base))
        self.assertFalse(compare(frame(tint=30),base))
        self.assertFalse(compare(frame(8,1),base))
        self.assertFalse(compare(frame(5,6),frame(4,1)))
        self.assertFalse(compare(frame(5,6,land=2),base))
        self.assertTrue(projected_response("Creek",dict(
            Clear={"mean_abs_difference":{"water":.1}},
            Caustics={"mean_abs_difference":{"water":.46,"land":.1}})))

    def test_launch(self):
        for load in (0,1):
            lines = [f"WaterLab: Launch load={load} length=2.44 beam=1 head=.235 speed=4 spray={load}"]
            for frame in WAKE_FRAMES:
                t = frame/30
                distance = min(11,max(0,t-1)*4)
                active = int(1<=t<3.75)*load
                wave = .1*load*(t>1)
                lines.append(f"WaterLab: Wake frame={frame} time={t} y={distance-5.5} progress={distance*load/11} "
                             f"active={active} peak={wave} trail={wave} pool=285000 added=0 removed=0 error=0 crc={frame}")
            log = "\n".join(lines)
            run = passage(log,load)
            self.assertEqual(run["peak_relative_error"],0)
            if load:
                no_spray = passage(log.replace("spray=1","spray=0"),True,False)
                check_cells(run,no_spray)
                no_spray["samples"][2]["crc"] += 1
                with self.assertRaisesRegex(ValueError,"field at frame 69"):
                    check_cells(run,no_spray)
            for good, bad in [("time=1.5","time=1.4"),("y=5.5","y=0"),("added=0","added=1"),
                              ("pool=285000","pool=286000"),("error=0","error=nan"),
                              ("trail=0.1","trail=0") if load else ("peak=0.0","peak=0.1")]:
                with self.subTest(loaded=load,field=good), self.assertRaises(ValueError):
                    passage(log.replace(good,bad,1 if good.startswith("pool") else -1),load)

    def test_open_sea_delivery(self):
        lines = ["WaterLab: Inlet supply=2.882031 initial=248 amplitude=0.16 period=18"]
        for t in range(1,55):
            level = .16*math.sin(math.tau*t/18)
            lines.append(f"WaterLab: Exchange frame={30*t} scheduled={t} seconds={t} level={level} "
                         f"pool=248 added={8*t} removed={8*t} error=0 river=2.9 sea={4 if t%2 else -4}")
        log = "\n".join(lines)
        self.assertAlmostEqual(exchange(log)["last_two_tides_net_export_m3"], 36*2.882031)
        for field, bad in [("supply=2.882031","supply=2.809375"),
                           ("frame=60 ", "frame=30 "), ("level=0.", "level=1."),
                           ("scheduled=1 ", "scheduled=0 "), ("sea=-4", "sea=4"),
                           ("river=2.9", "river=-2.9"), ("pool=248", "pool=247"),
                           ("added=8 ", "added=1 "), ("error=0", "error=inf")]:
            with self.subTest(field=field), self.assertRaises(ValueError):
                exchange(log.replace(field, bad))

    def test_sky_outside_the_underwater_grid(self):
        coast = bytes([32,36,75,90,178,131])*(320*90)
        clear = bytes([10,91,98])*(320*180)
        self.assertEqual(check_reel(coast,coast,clear)["leak_samples"], 0)
        cyan = bytes([34,230,180])*80
        with self.assertRaisesRegex(ValueError, "sky"):
            check_reel(coast,coast,cyan+clear[len(cyan):])
        with self.assertRaisesRegex(ValueError, "detail"):
            check_reel(clear,coast,clear)

    def test_rock_crossing(self):
        image = bytearray([92,78,53])*(320*180)
        self.assertEqual(check_entry(image), 0)
        start = 3*(75*320+101)
        image[start:start+3*9] = bytes([184,212,226])*9
        with self.assertRaisesRegex(ValueError, "rock"):
            check_entry(image)

    def test_rock_in_snell_window(self):
        def ridge(sky,rock,height):
            return bytes(sky if y<height+x//17 else rock for y in range(142) for x in range(268))
        dry=ridge(190,77,48)
        for portable,sky,rock in ((False,168,129),(True,126,91)):
            bent=ridge(sky,rock,84)
            self.assertEqual(check_window(dry,bent,portable)["second_edge"],0)
            with self.assertRaisesRegex(ValueError,"Second"):
                check_window(dry,ridge(sky,rock,48),portable)
            with self.assertRaisesRegex(ValueError,"Missing dry"):
                check_window(bytes(len(dry)),bent,portable)
            with self.assertRaisesRegex(ValueError,"Missing rock"):
                check_window(dry,ridge(sky,sky,84),portable)
            # Textured water without sky or rock behind it.
            with self.assertRaisesRegex(ValueError,"Missing rock"):
                water=54 if portable else 96
                check_window(dry,ridge(water+9,water-9,84),portable)
            with self.assertRaises(ValueError):
                check_window(dry,bent[:-1],portable)

    def test_moving_sand_reflection(self):
        def rows(offset, warm=45, cold=1):
            # A few glints below the edge should leave its median intact.
            return bytes(warm if y<=24+offset or x<5 else cold for y in range(48) for x in range(120))
        for offset in (-6,0,6):
            self.assertEqual(check_entry_edge(rows(offset),87),offset)
        for offset in (-11,-7,7,10):
            with self.assertRaisesRegex(ValueError,"Broken reflection"):
                check_entry_edge(rows(offset),87)
        self.assertEqual(check_entry_edge(rows(-13),87,earlier=True),-13)
        for offset in (-6,0,9):
            with self.assertRaisesRegex(ValueError,"early cutoff"):
                check_entry_edge(rows(offset),87,earlier=True)
        for pixels in (rows(0,10), rows(0,cold=12), rows(0)[:-1]):
            with self.assertRaises(ValueError):
                check_entry_edge(pixels,87)
        with self.assertRaises(ValueError):
            check_entry_edge(rows(0),89)

    def test_underwater_band(self):
        w=930
        # A naturally sharp boundary should pass, even with a few glints.
        frame=bytearray([52])*(w*58)+bytearray([139])*(w*38)
        frame[25*w:25*w+52]=bytes([97])*52
        self.assertEqual(check_grazing(frame),52)
        for x in range(420):
            frame[x+w*(43-x//24)]=93
        with self.assertRaisesRegex(ValueError,"grazing"):
            check_grazing(frame)
        with self.assertRaisesRegex(ValueError,"native"):
            check_grazing(frame[:-1])

    def test_distant_mobile_crest(self):
        frame=bytearray([105])*(770*84)
        self.assertEqual(check_crest(frame),0)
        for x in range(130):
            frame[x+770*(12+round(.078*x))]=211
        with self.assertRaisesRegex(ValueError,"Distant wave"):
            check_crest(frame)
        with self.assertRaisesRegex(ValueError,"native"):
            check_crest(frame[:-1])

    def test_portable_surfacing(self):
        def split(y):
            return bytes([172,155,146])*(320*y)+bytes([20,82,96,22,96,112])*(160*(180-y))
        for i,y in ((418,79),(419,115),(420,152)):
            self.assertEqual(check_portable_exit(split(y),i),y)
            with self.assertRaisesRegex(ValueError,"row"):
                check_portable_exit(split(y-22),i)
        with self.assertRaisesRegex(ValueError,"row"):
            check_portable_exit(split(180),418)
        bad=bytearray(split(115))
        bad[3*(165*320+40)+1]=221
        with self.assertRaisesRegex(ValueError,"seam"):
            check_portable_exit(bad,419)

    def test_wave_crossing_from_below(self):
        field = bytearray([18,88,110,32,112,125])*(320*90)
        self.assertEqual(check_exit(field), 0)
        start = 3*(102*320+30)
        field[start:start+3*90] = bytes([78,164,168])*90
        with self.assertRaisesRegex(ValueError,"seam"):
            check_exit(field)
        with self.assertRaisesRegex(ValueError,"contrast"):
            check_exit(bytes([18,90,115])*(320*180))

    def test_follow_the_sunset_ascent(self):
        water = bytes([18,88,110,32,112,125])*(320*90)
        sky = bytes([210,177,135])*(320*180)
        def surface(row):
            return sky[:row*320*3]+water[row*320*3:]
        for first in (419,420,421,422):
            frames = {n:surface(max(0,112+40*(n-first))) for n in ASCENT_FRAMES}
            self.assertEqual(check_ascent(frames),{first-2:0,first-1:0})
            for n in (first-2,first-1):
                bad = bytearray(frames[n])
                start = 3*(102*320+26)
                bad[start:start+124*3] = bytes([211,180,159])*124
                with self.assertRaisesRegex(ValueError,"seam"):
                    check_ascent({**frames,n:bad})
        with self.assertRaisesRegex(ValueError,"Missing"):
            check_ascent({419:water})
        for above in ((),(417,418,419,420,421,422),(418,419,420,421,422),(419,421,422)):
            with self.assertRaisesRegex(ValueError,"crossing"):
                check_ascent({n:sky if n in above else water for n in ASCENT_FRAMES})

    def test_reflected_detail(self):
        w,h = DETAIL_SIZE
        # A broad crest has similar contrast to one with a comb of bright
        # scanlines. A constant color and a flat gradient must fail too.
        def rows(f):
            return b"".join(bytes([round(96+f(y))])*w for y in range(h))

        smooth = rows(lambda y: 16*math.sin(.2*y))
        banded = rows(lambda y: 16*math.sin(.2*y)+6*(-1)**y)
        middle = rows(lambda y: 16*math.sin(.2*y)+2*(-1)**y)
        for portable in (False,True):
            self.assertEqual(check_reflected_detail(smooth,portable)["hard_steps"],0)
            self.assertGreater(check_reflected_detail(banded,portable,earlier=True)["step_ratio"],.46)
            with self.assertRaisesRegex(ValueError, "original reflection"):
                check_reflected_detail(smooth,portable,earlier=True)
            for bad in (smooth[:-1],banded,rows(lambda y: 0),rows(lambda y:y/6)):
                with self.assertRaises(ValueError):
                    check_reflected_detail(bad,portable)
        self.assertGreater(check_reflected_detail(middle,False)["step_ratio"],.32)
        with self.assertRaises(ValueError):
            check_reflected_detail(middle,True)

    def test_reflected_scale(self):
        # Doubling the image size duplicates columns but introduces no
        # new steps. The relative edge energy should stay the same.
        self.assertEqual(detail_region(720),(703,28,344,241))
        self.assertEqual(detail_region(1440),(1405,56,688,481))
        self.assertEqual(detail_region(2160),(2108,84,1032,722))
        w,h = DETAIL_SIZE
        lines = [round(96+16*math.sin(.2*y)) for y in range(h)]
        small = b"".join(bytes([v])*w for v in lines)
        large = b"".join(bytes([v])*(4*w) for v in lines)
        a = check_reflected_detail(small,False)
        b = check_reflected_detail(large,False,2160)
        self.assertEqual(a["step_ratio"],b["step_ratio"])
        with self.assertRaises(ValueError):
            check_reflected_detail(large,False,1080)

    def test_reflected_motion(self):
        w,h = DETAIL_SIZE
        def wave(n):
            return b"".join(bytes([round(84+16*math.sin(.2*y+.5*n))])*w for y in range(h))

        frames = {n:wave(n) for n in DETAIL_FRAMES}
        second = DETAIL_FRAMES[1]
        for portable in (False,True):
            stats = check_reflected_motion(frames,portable)
            self.assertGreater(stats[second]["change"],2)
            frozen = frames[second-1]
            flash = bytes(p+40 for p in frames[second])
            with self.assertRaisesRegex(ValueError,"Missing underwater"):
                check_reflected_motion({},portable)
            with self.assertRaisesRegex(ValueError,f"Frame {second}"):
                check_reflected_motion({**frames,second:frozen[:-1]},portable)
            for bad in (frozen,flash):
                with self.assertRaisesRegex(ValueError,"Frozen reflection"):
                    check_reflected_motion({**frames,second:bad},portable)

    def test_localized_bed_reflection(self):
        dark = bytes(320*180*3)
        light = bytes([20])*len(dark)
        offset = 320*90*3
        reflected = dark[:offset]+light[offset:]
        self.assertEqual(check_reflection(dark,reflected), dict(reflection=20,sky=0))
        with self.assertRaisesRegex(ValueError,"Missing"):
            check_reflection(dark,dark)
        with self.assertRaisesRegex(ValueError,"sky"):
            check_reflection(dark,light)

    def test_breaking_crest(self):
        record = "WaterLab: Breakers draw=1 time=7.033334 parcels=535 air=10.443479 litres=296382.273 error=.001"
        live = breaker_meter(record,True,True)
        control = breaker_meter(record.replace("draw=1","draw=0"),False,True)
        for bad in ("",record.replace("10.443479","5.77"),record.replace("7.033334","0.08"),
                    record.replace(".001","1.22"),record.replace("535","0")):
            with self.assertRaises(ValueError):
                breaker_meter(bad,True,True)
        with self.assertRaises(ValueError):
            breaker_meter(record,True,False)
        calm = record.replace("10.443479","0").replace("535","0")
        self.assertEqual(breaker_meter(calm,True,False)["air"],0)
        quiet = bytes(320*180*3)
        local = bytearray(quiet)
        local[55*320*3:98*320*3] = bytes([14])*(43*320*3)
        self.assertEqual(breaker_compare(live,control,local)["near"],14)
        with self.assertRaisesRegex(ValueError,"visible spray"):
            breaker_compare(live,control,quiet)
        with self.assertRaisesRegex(ValueError,"outside"):
            breaker_compare(live,control,bytes([14])*len(quiet))
        with self.assertRaisesRegex(ValueError,"litres"):
            breaker_compare(live,{**control,"litres":live["litres"]+1},local)

    def test_portable_breaking_crest(self):
        record = "WaterLab: Breakers draw=1 time=7.033334 parcels=18 air=6.591797 litres=296400.17 error=-.004"
        live = breaker_meter(record,True,True,portable=True)
        self.assertEqual(live["parcels"],18)
        for bad in (record.replace("6.591797","6.111"),record.replace("draw=1","draw=0")):
            with self.assertRaises(ValueError):
                breaker_meter(bad,True,True,portable=True)
        with self.assertRaises(ValueError):
            breaker_meter(record,True,True)
        with self.assertRaisesRegex(ValueError,"visible spray"):
            breaker_compare(live,{**live,"draw":0},bytes(320*180*3))

    def test_water_pick(self):
        log = "WaterLab pick age=3 time=10.90 z=-7.6 depth=1.1 uv=0.4,0.52 error=0.013"
        ok = bytes([4])*(320*180*3)
        self.assertEqual(picked(log,ok,.25)["height_cm"],-7.6)
        for broken in ("", log*2, log.replace("0.013","2"), log.replace("1.1","0"), log.replace("age=3","age=16")):
            with self.assertRaises(ValueError):
                picked(broken,ok,.25)
        with self.assertRaises(ValueError):
            picked(log,bytes(320*180*3),.72)

    def test_waterline_controls(self):
        row = 320*3
        dry = bytes(180*row)
        wet = bytes([35])*(180*row)
        line = dry[:95*row]+wet[95*row:]
        views = {z: view_change(dry, frame) for z,frame in [(54,dry), (0,line), (-65,wet)]}
        self.assertEqual(views[0]["changed_rows"], 85)
        check_views(views)
        for z, wrong in ((54,0), (0,-65), (-65,54)):
            with self.assertRaises(ValueError):
                check_views({**views,z:views[wrong]})
        with self.assertRaises(ValueError):
            view_change(dry, wet[1:])

    def test_waterfall_texture(self):
        # A stationary vertical curtain stays identical across rows.
        rng = random.Random(17)
        pattern = [rng.choice((-1, 1)) for x in range(128)]
        rigid = strands([155+33*x for x in pattern]*80, 128)
        self.assertEqual(rigid["correlation"], 1)
        with self.assertRaisesRegex(ValueError, "rigid"):
            check_strands([rigid])
        with self.assertRaisesRegex(ValueError, "texture"):
            check_strands([strands([210]*(128*80), 128)])
        with self.assertRaisesRegex(ValueError, "noisy"):
            check_strands([strands([rng.randrange(105, 215) for _ in range(128*80)], 128)])
        check_strands([strands([155+20*x+rng.choice((-25, 25)) for x in pattern*80], 128)])
        with self.assertRaisesRegex(ValueError, "crop"):
            strands([127, 110], 128)

    def test_foam_seams(self):
        width = 192
        def measure(signal):
            return foam_edges(bytes(signal)*width, width)
        smooth = measure([abs(x%64-32)*4 for x in range(width)])
        check_foam([smooth])
        self.assertEqual(smooth["aligned"],0)
        with self.assertRaisesRegex(ValueError, "contrast"):
            check_foam([measure([110]*width)])
        # A vertical step, a diagonal step and a single bad image must all fail.
        vertical = measure([60 if x<96 else 140 for x in range(width)])
        diagonal = foam_edges(bytes(60 if x<y else 140 for y in range(width) for x in range(width)),width)
        for sample in (vertical,diagonal):
            with self.assertRaisesRegex(ValueError, "seams"):
                check_foam([sample,smooth,smooth])
        with self.assertRaisesRegex(ValueError, "crop"):
            foam_edges(bytes(128),64)
        with self.assertRaisesRegex(ValueError, "crop"):
            foam_edges(bytes(64*64),64,bytes(64))
        # A frond may hide its own straight edges, never a seam beside it.
        def frond(seam):
            rgb = bytearray()
            for y in range(width):
                for x in range(width):
                    v = 220 if seam and x<130 else 140
                    rgb += bytes((60,75,20) if x<40 and x%12<6 else (v,v,v))
            grey = bytes((rgb[i]*77+rgb[i+1]*150+rgb[i+2]*29)>>8 for i in range(0,len(rgb),3))
            return grey,leaves(bytes(rgb),width)
        grey, skip = frond(False)
        self.assertGreater(foam_edges(grey,width)["aligned"],30)
        self.assertEqual(foam_edges(grey,width,skip)["aligned"],0)
        grey, skip = frond(True)
        with self.assertRaisesRegex(ValueError, "seams"):
            check_foam([foam_edges(grey,width,skip)])
        # Separate bright bubbles 14 px apart line up at four points without a seam.
        dots = bytes(140 if x%14==0 and y%14==0 else 60 for y in range(width) for x in range(width))
        self.assertEqual(foam_edges(dots,width)["aligned"],0)

    def test_original_foam_fault(self):
        path = Path(__file__).resolve().parents[1]/"Docs"/"foam-original.png"
        pixels = png_luma(path,640,360)
        with self.assertRaisesRegex(ValueError, "seams"):
            check_foam([foam_edges(pixels,640)])

    def test_foam_motion(self):
        # The camera moves past the foam. Enforce close-up contrast at the
        # original three viewpoints without demanding a raft in every frame.
        good = {f: dict(aligned=3,peaks=130,contrast=36 if f<450 else 14,change=2)
                for f in FOAM_SEQUENCE}
        self.assertEqual(check_foam_motion(good)["p95"],3)
        with self.assertRaisesRegex(ValueError, "frames"):
            check_foam_motion({f: good[f] for f in FOAM_FRAMES})
        for span, prop, value, reason in (
                ([FOAM_FRAMES[0]], "contrast", 15, "contrast"),
                (range(366,448), "peaks", 10, "detail"),
                ([453], "change", 0, "motion"),
                ([450], "aligned", 61, "seams"),
                (range(454,462), "aligned", 26, "seams"),
                (range(422,480), "aligned", 12, "seams"),
                (range(422,480), "contrast", 6, "contrast")):
            with self.subTest(prop=prop,value=value), self.assertRaisesRegex(ValueError,reason):
                check_foam_motion({f: dict(s, **{prop:value}) if f in span else s for f,s in good.items()})

    def test_spray_detail(self):
        # Four 12 by 12 patches. The lower right is bright and uniform.
        moving = bytes(152+4*abs(x-6) for x in range(12))
        smooth = b"".join(bytes(p+abs(y-6)*2 for p in moving) for y in range(12))
        cloud = bytes([201])*12
        rows = [smooth[i:i+12] for i in range(0,144,12)]
        tiled = b"".join(row*2 for row in rows)+b"".join(row+cloud for row in rows)
        self.assertEqual(spray_sample(tiled,24)["flat"],.25)
        with self.assertRaisesRegex(ValueError,"patches"):
            spray_sample(tiled[:-1],24)
        good = spray_sample(smooth,12)
        self.assertEqual(good["vertical"],2)
        self.assertEqual(good["flat"],0)
        for mobile,period in ((False,FOAM_SEQUENCE),(True,FOAM_SEQUENCE),(True,LANDING_FRAMES)):
            options = dict(mobile=mobile,motion=period==FOAM_SEQUENCE)
            samples = dict.fromkeys(period,good)
            check_spray(samples,**options)
            for patch in (dict(mean=60),dict(contrast=0),dict(flat=.23),dict(vertical=7)):
                with self.assertRaises(ValueError):
                    check_spray({**samples,period[-1]:dict(good,**patch)},**options)
            for patch in (dict(flat=.18 if mobile else .08),dict(vertical=.8),dict(vertical=4)):
                with self.assertRaisesRegex(ValueError,"noisy"):
                    check_spray(dict.fromkeys(period,dict(good,**patch)),**options)
            del samples[period[0]]
            with self.assertRaisesRegex(ValueError,"frames"):
                check_spray(samples,**options)

    def test_fall_moving_edges(self):
        # Both a falling and a rising edge can show through the churning pool.
        for tilt in (-10,0,10):
            pixels = bytes(130 if x<30+round(tilt*y/52) else 176
                           for y in range(52) for x in range(64))
            for data in (pixels,bytes(255-v for v in pixels)):
                self.assertEqual(column_step(data,64),46)
        self.assertEqual(column_step(bytes(range(64))*52,64),3)
        for malformed in (pixels[:65],pixels[:-1],b""):
            with self.assertRaisesRegex(ValueError,"crop"):
                column_step(malformed,64)
        good = dict(mean=197,contrast=8,sharp_fraction=.003,left=6,right=8,change=6)
        rows = dict.fromkeys(FOAM_SEQUENCE,good)
        self.assertEqual(check_impact_motion(rows)["peak"],8)
        with self.assertRaisesRegex(ValueError,"120"):
            check_impact_motion(dict.fromkeys(LANDING_FRAMES,good))
        for field,value in (("left",24),("right",28),("change",0)):
            with self.assertRaises(ValueError):
                check_impact_motion({**rows,430:dict(good,**{field:value})})
        with self.assertRaisesRegex(ValueError,"Straight"):
            check_impact_motion(dict.fromkeys(FOAM_SEQUENCE,dict(good,right=14)))
        with self.assertRaisesRegex(ValueError,"hard columns"):
            check_impact_motion({**rows,421:dict(good,sharp_fraction=.025)})

    def test_fall_contact(self):
        textured=bytes(range(181,204))+bytes(range(204,181,-1))
        sample=landing_sample(textured*8,len(textured))
        self.assertEqual(sample["sharp_fraction"],0)
        check_landing([sample])
        with self.assertRaisesRegex(ValueError,"texture"):
            check_landing([landing_sample(bytes([198])*64,16)])
        slots=bytes([181]*12+[212]*12)
        with self.assertRaisesRegex(ValueError,"hard columns"):
            check_landing([landing_sample(slots*10,len(slots))])

    def test_finite_delivery(self):
        flight = .8350136
        lines = [f"WaterLab: Falls flow=120 duration=2.50 first={flight}"]
        for frame in FRAMES:
            t = frame/30
            sent = min(t, 2.5)*120
            landed = max(0, min(t-flight, 2.5))*120
            pool = 750+landed-10*t
            lines.append(f"WaterLab: Delivery frame={frame} seconds={t} pool={pool} stored={300-sent} "
                         f"airborne={sent-landed} landed={landed} added={landed} drained={10*t} error=0")
        log = "\n".join(lines)
        self.assertEqual(ledger(log, expected_rate=120)["supply_litres"], 300)
        with self.assertRaisesRegex(ValueError, "every resolution"):
            ledger(log, expected_rate=123)
        with self.assertRaisesRegex(ValueError, "duration"):
            ledger(log.replace("duration=2.50", "duration=2.00"))
        with self.assertRaisesRegex(ValueError, "added"):
            ledger(log.replace("added=0", "added=48", 1))
        with self.assertRaisesRegex(ValueError, "balance"):
            ledger(log.replace("pool=746.0", "pool=745.0"))
        with self.assertRaisesRegex(ValueError, "Missing"):
            ledger("\n".join(lines[:-1]))


if __name__ == "__main__":
    unittest.main()
