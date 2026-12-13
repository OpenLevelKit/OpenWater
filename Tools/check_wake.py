"""Compare the survey launch with and without its moving pressure field."""
import json
import statistics

from check_render import ROOT, check_deck, patch, read_frame
from unreal_log import read_log, telemetry

FRAMES = [15,45,69,90,114,144]
FIELDS = "frame time y progress active peak trail pool added removed error crc".split()


def passage(log, loaded, spray=True):
    [settings] = telemetry(log, "Launch", "load length beam head speed spray".split())
    if settings != dict(load=float(loaded),length=2.44,beam=1,head=.235,speed=4,spray=float(loaded and spray)):
        raise ValueError(f"Unexpected boat setup {settings}")
    rows = list(telemetry(log, "Wake", FIELDS))
    if [row["frame"] for row in rows] != FRAMES:
        raise ValueError("Missing or unordered wake observations")
    initial = rows[0]["pool"]
    if initial < 1000 or rows[0]["peak"] > 1.e-4:
        raise ValueError("Expected a still basin before departure")
    residual = 0.
    for row in rows:
        t = row["frame"]/30
        distance = min(11, max(0,t-1)*4)
        progress = distance/11 if loaded else 0
        if not (abs(t-row["time"]) < .001 and abs(row["y"]+5.5-distance) < .001 and
                abs(row["progress"]-progress) < .001 and row["active"] == (loaded and 1 <= t < 3.75)):
            raise ValueError(f"Track, pressure clock or activation mismatch at {t} s")
        if row["added"] != 0 or row["removed"] != 0:
            raise ValueError("A moving pressure field must not add or remove water")
        residual = max(residual, abs(row["error"])/initial, abs(row["pool"]-initial)/initial)
        if not loaded and row["peak"] > 1.e-4:
            raise ValueError("The control boat displaced the surface")
    if residual > 2.e-5:
        raise ValueError("Wake lost volume")
    if loaded and (rows[2]["peak"]<.025 or rows[3]["trail"]<.01 or rows[-1]["trail"]<.001):
        raise ValueError("Missing wake during or after the passage")
    return dict(peak_relative_error=residual,samples=rows)


def check_cells(loaded, no_spray):
    for left,right in zip(loaded["samples"],no_spray["samples"],strict=True):
        if left["crc"] != right["crc"]:
            raise ValueError(f"Spray changed the simulated field at frame {left['frame']}")


def images():
    changes = []
    cases = ("SurveyControl", "SurveySeries", "SurveyNoSpray")
    for frame in FRAMES:
        shots = [read_frame(ROOT.parent/"Saved"/case/f"Frame{frame:04d}.png")
                 for case in cases]
        if frame == 90:
            for case, shot in zip(cases, shots, strict=True):
                check_deck(shot, case)
        # Fixed camera. The track and its surrounding water span the centre.
        crops = (patch(img,30,42,260,100) for img in shots[:2])
        changes.append(statistics.mean(abs(x-y) for x,y in zip(*crops)))
    if changes[0] > 2 or min(changes[2:4]) < max(.6,changes[0]*2):
        raise ValueError(f"Check the launch controls and moving wave field {changes}")
    return changes


if __name__ == "__main__":
    folder = ROOT/"Survey"
    result = {case:passage(read_log(folder/f"{case}.log"),case!="SurveyControl",case!="SurveyNoSpray")
              for case in ("SurveyControl","SurveySeries","SurveyNoSpray")}
    check_cells(result["SurveySeries"],result["SurveyNoSpray"])
    result["differences"] = images()
    (folder/"wake.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
    print("Survey pass verified",result["differences"],
          "peak relative error",result["SurveySeries"]["peak_relative_error"])
