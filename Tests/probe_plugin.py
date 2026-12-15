"""Run in a content-only UE project with the extracted Win64 editor ZIP."""
import unreal

domain = unreal.load_class(None, "/Script/OpenWater.OpenWaterDomain")
material = unreal.load_asset("/OpenWater/Materials/M_OpenWater")
if not domain or not isinstance(material, unreal.MaterialInterface):
    raise RuntimeError("Could not load the OpenWater domain and water material")
unreal.log("OpenWater packaged plugin probe passed")
