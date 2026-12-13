"""Fetch the WaterLab showcase sources from Poly Haven (CC0)."""
from pathlib import Path
import hashlib
import json
from urllib.request import Request, urlopen
from concurrent.futures import ThreadPoolExecutor

ROOT = Path(__file__).resolve().parents[1] / "build" / "Haven"
ROOT.mkdir(parents=True, exist_ok=True)

def get(url):
    req = Request(url, headers={"User-Agent":"OpenWater/0.2 (Unreal Engine sample scene)"})
    with urlopen(req, timeout=90) as response:
        return response.read()

def fetch(pair):
    name, info = pair
    path = ROOT/name
    if not path.exists() or hashlib.md5(path.read_bytes()).hexdigest() != info["md5"]:
        data = get(info["url"])
        if hashlib.md5(data).hexdigest() != info["md5"]:
            raise RuntimeError("Unexpected download for "+name)
        path.write_bytes(data)
    print(name, path.stat().st_size, flush=True)

assets = {}
for name in ["rock_moss_set_01","rock_moss_set_02","rock_face_02","fern_02","river_small_rocks","monbachtal_riverbank","pine_sapling_small","dead_tree_trunk_02"]:
    files = json.loads(get("https://api.polyhaven.com/files/"+name))
    if "hdri" in files:
        assets[name+".hdr"]=files["hdri"]["4k"]["hdr"]
        continue
    if name=="pine_sapling_small":
        assets[name+".fbx"]=files["fbx"]["1k"]["fbx"]
        for part in ["bark","twig"]:
            for key,suffix in [("diff","D"),("nor_dx","N"),("rough","R"),("alpha","A")]:
                if part+"_"+key in files:
                    assets[name+"_"+part+"_"+suffix+".jpg"]=files[part+"_"+key]["1k"]["jpg"]
        continue
    if "fbx" in files:
        assets[name+".fbx"]=files["fbx"]["2k"]["fbx"]
    for typ,suffix in [("Diffuse","D"),("nor_dx","N"),("Rough","R"),("Alpha","A")]:
        if typ in files:
            assets[name+"_"+suffix+".jpg"]=files[typ]["2k"]["jpg"]
with ThreadPoolExecutor(3) as pool:
    list(pool.map(fetch,assets.items()))
