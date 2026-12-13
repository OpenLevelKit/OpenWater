"""Measure three matched views above, across and below a quiescent free surface."""
import json
import statistics

from check_render import ROOT, patch, read_frame


def compare(control, treated):
    if len(control) != 320*180*3 or len(treated) != len(control):
        raise ValueError("Expected matched RGB frames")
    change = bytes(abs(a-b) for a,b in zip(control, treated))
    rows = [statistics.mean(patch(change,0,y,320,1)) for y in range(180)]
    return dict(frame=statistics.mean(rows), top=statistics.mean(rows[:85]),
                bottom=statistics.mean(rows[105:]), changed_rows=sum(d>5 for d in rows))


def check(views):
    if views[54]["frame"] > 1.5:
        raise ValueError("Visible change above the water")
    line = views[0]
    if line["top"] > 1.5 or line["bottom"] < 12 or not 80 <= line["changed_rows"] <= 90:
        raise ValueError("Waterline moved away from the near-plane intersection")
    if views[-65]["frame"] < 12 or views[-65]["bottom"] < 12:
        raise ValueError("No visible underwater attenuation")


if __name__ == "__main__":
    folder = ROOT / "Shore" / "Dive" / "Off"
    views = {z: compare(read_frame(folder/f"Eye{z}-Control.png"), read_frame(folder/f"Eye{z}.png"))
             for z in (54,0,-65)}
    (folder/"waterline.json").write_text(json.dumps(views,indent=2)+"\n",encoding="utf-8")
    check(views)
    print("Underwater controls passed", views)
