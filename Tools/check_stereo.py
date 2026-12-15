"""Check both eyes of the WaterLab stereo emulator independently."""
import json
import struct
from statistics import mean

from check_dive import difference
from check_render import ROOT, patch, read_frame, read_rgb
from check_transmission import red, red_mask, write_comparison
from unreal_log import read_log


OUTPUT = ROOT/"Shore"/"Stereo"
MODES = ("Separate", "Instanced")
EYES = {"left":105, "right":214}  # Center of each stone bar at 320 x 180.


def markers(layer, solid, empty):
    """Discard the above-water marker and compare silhouettes around the bar."""
    scores = {}
    for eye, x in EYES.items():
        region = (x-29, 55, 64, 48)
        disc = (x+8, 78, 6, 7)
        air = (x-32, 75, 6, 4)
        bar = (x-1, 78, 3, 10)
        if red(empty, disc)>-30 or min(red(f, disc) for f in (layer,solid))<60:
            raise ValueError(f"Missing submerged marker or bad control in {eye} eye")
        for frame in (layer, solid, empty):
            if red(frame, air)<120 or red(frame, bar)>32:
                raise ValueError(f"Air marker missing or marker leaks through bar in {eye} eye")
        blocked = red_mask(empty, region)
        a, b = (red_mask(f, region)-blocked for f in (layer,solid))
        if not 850<len(b)<1300:
            raise ValueError(f"Invalid {eye} reference silhouette ({len(b)} pixels)")
        score = len(a & b)/len(a | b)
        if score<.965:
            raise ValueError(f"Incorrect submerged outline in {eye} eye ({score:.2%} overlap)")
        scores[eye] = round(score,5)
    return scores


def immersion(wet, dry, height):
    change = difference(wet, dry)
    values = {}
    for i, eye in enumerate(EYES):
        x = i*160+4
        upper = mean(patch(change,x,0,152,100))
        lower = mean(patch(change,x,152,152,26))
        if height==0:
            # With wind on, the near plane intersects the mesh at a
            # different projected height for each eye.
            onset = next((j for j in range(180) if mean(patch(change,x,j,152,1))>10),180)
            if upper>1.5 or not 124<=onset<=146 or lower<20:
                raise ValueError(f"Lost waterline in {eye} eye ({upper:.1f}, {onset}, {lower:.1f})")
        elif upper<35 or lower<18:
            raise ValueError(f"Missing underwater shading in {eye} eye ({upper:.1f}, {lower:.1f})")
        values[eye] = dict(upper=round(upper,2), lower=round(lower,2))
        if height==0:
            values[eye]["onset"] = onset
    return values


def sand_strip(view):
    """Count exposed sand in a native 380 x 100 strip across each waterline."""
    scores = {}
    for eye, x in (("left",540), ("right",1200)):
        rgb = read_rgb(view,f"crop=380:100:{x}:770",38000)
        scores[eye] = sum(r>b+20 and r>g+6 for r,g,b in struct.iter_unpack("BBB",rgb))
    return scores


def contact(wet, dry):
    # Bed shading alone produces a continuous amber line where the free
    # surface is clipped by the near plane. Keep the same sand in the control.
    for eye in EYES:
        if wet[eye]>100 or dry[eye]<12000:
            raise ValueError(f"Check sand at the {eye} waterline ({wet[eye]} wet, {dry[eye]} control)")
    return dict(wet=wet, dry=dry)


def capture(mode, folder, signature, pct=100):
    path = OUTPUT/mode/folder/"Frame343"/f"Input{pct}"/"Lumen.png"
    log = read_log(path.with_suffix(".log"))
    instanced = mode=="Instanced"
    required = ["RHI D3D12 with Feature Level SM6 is supported and will be used",
                "XR: Instanced Stereo Rendering is "+("Enabled" if instanced else "Disabled"),
                "WaterLab: View Shore 1920 x 1080, camera=0, optics=0",
                "WaterLab: Grid 384 x 288,", "WaterLab: Waves Off, sunset=0",
                f"WaterLab: r.ScreenPercentage={pct}", "WaterLab: "+signature]
    if signature=="Transmission Layer active=1":
        required.append(f"OpenWater: stereo depth 1920 x 1080 instanced={int(instanced)}")
    for text in required:
        if text not in log:
            raise ValueError(f"Missing {text} for {path}")
    return path


def check(mode, views):
    def marker(name, pct=100):
        detail = f"Transmission {name} active={int(name=='Layer')}"
        return capture(mode, f"Off/Layers/{name}", detail, pct)

    def add_view(key, title, label, image, controls, focus, description):
        def url(path):
            return path.relative_to(OUTPUT).with_suffix("").as_posix()
        views.append(dict(key=f"{mode.lower()}-{key}", title=f"{mode} · {title}", label=label,
                          file=url(image), modes={url(path):name for path,name in controls},
                          focus=focus, description=description))

    report = {}
    empty = marker("Empty")
    reference = read_frame(empty)
    for pct in (100,50):
        layer, solid = marker("Layer",pct), marker("Solid",pct)
        report[f"input{pct}"] = markers(read_frame(layer), read_frame(solid), reference)
        add_view(f"layer-{pct}",f"Submerged marker at {pct}%","Translucent",layer,
                 [(solid,"Opaque"), (empty,"No submerged marker · 100%")],"33% 47%",
                 "Drag across both eyes. The little disc stays in air. The bar should hide the same part of the large disc.")
    for height in (0,-45):
        folder = f"Dive/Eye{height}"
        label = f"Dive z={height}.000 view="
        wet = capture(mode, folder+"/Off", label+"1")
        dry = capture(mode, folder+"/NoView/Off", label+"0")
        report[folder] = immersion(read_frame(wet), read_frame(dry), height)
        if height==0:
            report["sand"] = contact(sand_strip(wet), sand_strip(dry))
        add_view("below" if height else "surface", "45 cm below" if height else "Waterline",
                 "Underwater view",wet,[(dry,"View effect off")],"33% 47%" if height else "33% 76%",
                 "Look for light on the bed in both eyes." if height else
                 "The open sky should match. Check the sand just below the surface in each eye.")
    return report


if __name__=="__main__":
    views = []
    report = {mode:check(mode,views) for mode in MODES}
    (OUTPUT/"check.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    write_comparison(OUTPUT,"Stereo water",views)
    print("Stereo water passed",report)
