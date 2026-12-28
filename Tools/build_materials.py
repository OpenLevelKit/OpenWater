"""Rebuild the original UE5.9 WaterLab material graphs from source."""
import unreal as u
import os
import sys
from pathlib import Path

sys.path.append(str(Path(__file__).resolve().parent))
from water_hlsl import shader

lib = u.EditorAssetLibrary
m = u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
host = "/Game/WaterLab/Materials"
plugin = "/OpenWater/Materials"
scans = "/Game/WaterLab/Scans/"
mp = u.MaterialProperty
st = u.MaterialSamplerType
u.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([host,plugin,scans.rstrip('/')], True)
for d in [host,plugin]:
    if not lib.does_directory_exist(d): lib.make_directory(d)

def asset(d,name,cls,factory):
    p=d+"/"+name
    obj=lib.load_asset(p) if lib.does_asset_exist(p) else tools.create_asset(name,d,cls,factory)
    if not obj: raise RuntimeError(p)
    return obj

def begin(name,d=host):
    global mat,pos
    mat=asset(d,name,u.Material,u.MaterialFactoryNew())
    if name in ("M_OpenWater","M_OpenWaterSides","M_OpenWaterPortable","M_Offshore"):
        mat.set_editor_properties(dict(shading_model=u.MaterialShadingModel.MSM_DEFAULT_LIT,has_pixel_animation=True))
    m.delete_all_material_expressions(mat)
    pos=0
    print("OW_MAT",name)

def node(typ,**props):
    global pos
    n=m.create_material_expression(mat,getattr(u,'MaterialExpression'+typ),-750,pos)
    pos+=220
    if not n: raise RuntimeError(typ)
    if props: n.set_editor_properties(props)
    return n

def link(src,dst,pin='',output=''):
    ok=m.connect_material_expressions(src,output,dst,pin) if isinstance(dst,u.MaterialExpression) else m.connect_material_property(src,output,dst)
    if not ok: raise RuntimeError(f'Cannot connect {src} output {output} to {dst} input {pin}')
    return dst

def constant(x):
    return node("Constant",r=x) if isinstance(x,(int,float)) else node("Constant3Vector",constant=u.LinearColor(*x,1))

def custom(title,code,n=3,**inputs):
    args=[]
    for name in inputs:
        item=u.CustomInput()
        item.set_editor_property('input_name',name)
        args.append(item)
    obj=node("Custom",description=title,code=code,inputs=args,
             output_type=getattr(u.CustomMaterialOutputType,'CMOT_FLOAT'+str(n)))
    for name,src in inputs.items():
        expr,pin=src if isinstance(src,tuple) else (src,'')
        link(expr,obj,name,pin)
    return obj

def finish():
    m.layout_material_expressions(mat)
    m.recompile_material(mat)
    if not lib.save_loaded_asset(mat,False): raise RuntimeError(mat.get_name())

def preview():
    # Standalone diagnostic material with no editor debug dependencies.
    begin("M_OpenWaterPreview",plugin)
    mat.set_editor_properties(dict(shading_model=u.MaterialShadingModel.MSM_UNLIT, two_sided=True))
    link(node("VertexColor"),mp.MP_EMISSIVE_COLOR)
    finish()

def rock_detail(p,d,n,r,wet,coast):
    # Transform's default basis is tangent to world, including Nanite meshes.
    basis=[link(constant(axis),node("Transform")) for axis in [(1.,0.,0.),(0.,1.,0.),(0.,0.,1.)]]
    def layer(suffix,sampler,normal=False):
        tex=node("TextureObject",texture=lib.load_asset(scans+"mossy_rock_"+suffix),sampler_type=sampler)
        return custom("Cliff "+suffix,shader("CliffDetail"),Map=tex,P=p,Axis=basis[2],NormalMode=constant(float(normal)))
    moss=layer("D",st.SAMPLERTYPE_COLOR)
    slopes=layer("N",st.SAMPLERTYPE_NORMAL,True)
    rough=layer("R",st.SAMPLERTYPE_LINEAR_COLOR)
    detail=custom("Rock grain","""
float2 fine=float2(dot(U,G),dot(V,G));
return normalize(float3(N.xy+.73*fine,N.z));
""",U=basis[0],V=basis[1],G=slopes,N=n)
    link(detail,mp.MP_NORMAL)
    if coast:
        base=custom("Stone and salt","""
float3 grain=Moss*float3(1.17,1.08,.98);
float light=dot(grain,float3(.23,.67,.1));
float3 face=D*float3(.84,.91,1.04)*(.56+2.7*light);
float stain=(1-smoothstep(2,60,P.z+30*light))*.23;
return lerp(face,grain,.33+.11*Axis.z)*lerp(1,float3(.62,.79,.68),stain);
""",P=p,D=d,Moss=moss,Axis=basis[2])
        return base,rough,wet
    base=custom("Lichen","""
float cover=saturate(.47+.25*Axis.z+.095*sin(.021*P.x+.013*P.y));
float3 tint=lerp(float3(.68,.75,.72),float3(.51,.77,.46),saturate(cover+.075));
return lerp(D*tint,Moss*1.28,cover)*(.77+saturate(dot(Moss,float3(.56,.85,.42))));
""",P=p,D=d,Moss=moss,Axis=basis[2])
    damp=custom("Falls spray zone","""
float nearFalls=length(P.xy-float2(-651,9))+.15*abs(P.z-182);
float rain=(1-smoothstep(112,339,nearFalls))*(1-smoothstep(337,411,P.z));
return max(W,saturate(1.5*rain*(1.23-R.x*.64)));
""",1,W=wet,P=p,R=rough)
    return base,rough,damp

def water_tint(albedo,p):
    return custom("Colour under simple mobile water","""
#if SHADING_PATH_MOBILE
// That water blends the bed with one grey opacity. Restore the ratio between
// channels for light going down and back. The rest level is world z=0, as in
// the wet band. Black leaves the bed alone.
float3 t=exp(2*min(0,P.z)*Tint);
D*=t/max(.02,dot(t,1./3.));
#endif
return saturate(D);
""",D=albedo,P=p,Tint=node("VectorParameter",parameter_name="WaterTintPerCm",default_value=u.LinearColor(0,0,0,0)))

def scene(rock_set=""):
    # The forest uses the original atlas at its native scale.
    coast=rock_set=="Reef"
    names=["rock_moss_set_01","rock_moss_set_02"]
    if not rock_set:
        names+=["rock_face_02","fern_02","river_small_rocks","dead_tree_trunk_02","pine_sapling_small_bark","pine_sapling_small_twig"]
    for name in names:
        begin("M_"+rock_set+"Rock"+name[-2:] if rock_set else "M_"+name)
        if name not in ("rock_face_02","river_small_rocks"):
            m.set_base_material_usage(mat,u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
        if name.startswith(("rock","dead","pine_sapling_small")):
            m.set_base_material_usage(mat,u.MaterialUsage.MATUSAGE_NANITE)
        def sample(suffix,sampler):
            tex=lib.load_asset(scans+name+"_"+suffix)
            return node("TextureSample",texture=tex,sampler_type=sampler)
        d=sample("D",st.SAMPLERTYPE_COLOR)
        n=sample("N",st.SAMPLERTYPE_NORMAL)
        r=sample("R",st.SAMPLERTYPE_LINEAR_COLOR)
        if not rock_set: link(n,mp.MP_NORMAL)
        if name in ("fern_02","pine_sapling_small_twig"):
            mat.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_MASKED,two_sided=True,
                shading_model=u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE))
            link(sample("A",st.SAMPLERTYPE_LINEAR_COLOR),mp.MP_OPACITY_MASK,output="R")
            link(d,mp.MP_SUBSURFACE_COLOR)
            link(d,mp.MP_BASE_COLOR)
            link(r,mp.MP_ROUGHNESS,output="R")
        else:
            p=node("WorldPosition")
            wet=custom("Wetted rock","return 1-smoothstep(3,26,P.z+3*sin(P.x*.15+sin(P.y*.2)));",1,P=p)
            if name.startswith(("rock_moss","dead")):
                history=node("TextureObjectParameter",parameter_name="SurfaceHistory",
                    texture=lib.load_asset(plugin+"/RT_Field"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
                wet=custom("Recent high water","""
float2 uv=P.xy/float2(2400,1800)+.5;
float4 sampleValue=Texture2DSampleLevel(History,HistorySampler,uv,0);
float inside=all(uv>=0)&&all(uv<=1) ? 1 : 0;
float waterMark=sampleValue.b*100+2.0*sin(P.x*.15+sin(P.y*.2));
float splash=1-smoothstep(1,19,P.z-waterMark);
return max(.45*Base,splash*sampleValue.g*inside);
""",1,P=p,Base=wet,History=history)
            if rock_set: d,r,wet=rock_detail(p,d,n,r,wet,coast)
            if coast:
                stone=shallow_light(p,True)
                sub=custom("Water above rock","return S.w;",1,S=stone)
                link(custom("Wet stone","return D*lerp(.71,.34,W)*S.z;",D=d,W=wet,S=stone),mp.MP_BASE_COLOR)
                link(custom("Wet grain","return lerp(clamp(R.x,.52,.92),.26+.2*R.x,W*(1-S));",
                    1,R=r,W=wet,S=sub),mp.MP_ROUGHNESS)
                link(custom("Submerged response","return lerp(.41,.043,S);",1,S=sub),mp.MP_SPECULAR)
            else:
                albedo=custom("Wet albedo","return D*lerp(0.62,0.26,W);",D=d,W=wet)
                if name.startswith(("river","rock_moss","dead")) and not rock_set: albedo=water_tint(albedo,p)
                link(albedo,mp.MP_BASE_COLOR)
                link(custom("Wet roughness","return lerp(clamp(R.x,0.42,0.9),0.29,W);",1,R=r,W=wet),mp.MP_ROUGHNESS)
        finish()
    if rock_set: return
    begin("M_Forest")
    mat.set_editor_properties(dict(shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True,is_sky=True))
    sky=node("TextureSample",texture=lib.load_asset(scans+"monbachtal_riverbank"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    link(custom("Look direction","return -V;",V=node("CameraVectorWS")),sky,"UVs")
    link(custom("Daylight","return 1.5*min(C,12);",C=sky),mp.MP_EMISSIVE_COLOR)
    finish()

def paint():
    link(node("VertexColor"),mp.MP_BASE_COLOR)
    uv=node("TextureCoordinate")
    link(custom("Paint roughness","return Finish.x;",1,Finish=uv),mp.MP_ROUGHNESS)
    link(custom("Metal","return Finish.y;",1,Finish=uv),mp.MP_METALLIC)

def window():
    begin("M_BasinWindow")
    mat.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
        shading_model=u.MaterialShadingModel.MSM_UNLIT,translucency_pass=u.MaterialTranslucencyPass.MTP_BEFORE_DOF))
    surface=custom("Reflection and gauge",shader("BasinWindow"),4,
        Env=node("TextureObjectParameter",parameter_name="Environment",texture=lib.load_asset(scans+"monbachtal_riverbank"),
                 sampler_type=st.SAMPLERTYPE_LINEAR_COLOR),
        P=node("TextureCoordinate"),V=node("CameraVectorWS"))
    link(custom("Pane RGB","return S.rgb;",3,S=surface),mp.MP_EMISSIVE_COLOR)
    link(custom("Pane opacity","return S.w;",1,S=surface),mp.MP_OPACITY)
    finish()

def cedar():
    begin("M_Cedar")
    sample=custom("Deck grain",shader("Cedar"),4,Base=node("VertexColor"),P=node("WorldPosition"))
    link(custom("Sawn wood","return S.rgb;",3,S=sample),mp.MP_BASE_COLOR)
    link(custom("Surface finish","return S.w;",1,S=sample),mp.MP_ROUGHNESS)
    finish()

def buoy():
    begin("M_Buoy")
    paint()
    finish()

def launch():
    begin("M_Launch")
    paint()
    rt=lib.load_asset(plugin+"/RT_Field")
    def texture(label):
        return node("TextureObjectParameter",parameter_name=label,texture=rt,sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    lift=custom("Hull trim from the completed surface",shader("Launch"),
        Field=texture("WaterField"),History=texture("SurfaceHistory"),P=node("WorldPosition"),
        Pose=(node("VectorParameter",parameter_name="Pose",default_value=u.LinearColor(0,0,1,0)), "RGBA"),
        Track=node("VectorParameter",parameter_name="Track",default_value=u.LinearColor(0,1,0,0)))
    link(lift,mp.MP_WORLD_POSITION_OFFSET)
    finish()

def wind_waves(params):
    code=shader("WindWaves")
    height=node("ScalarParameter",parameter_name="WindHeightMetres",default_value=0.0)
    return custom("Wind chop and derivatives",code,WindHeight=height,**params)

def caustics():
    return dict(Projection=node("TextureObjectParameter",parameter_name="CausticField",
                    texture=lib.load_asset(plugin+"/RT_Field"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR),
                Strength=node("ScalarParameter",parameter_name="CausticStrength",default_value=0.))

def refraction_strength():
    return node("ScalarParameter",parameter_name="RippleRefraction",default_value=.069)

def tank_edges():
    return node("ScalarParameter",parameter_name="TankEdges",default_value=0.)

def interface(title,source,**inputs):
    angle=custom("Grazing view",
        "return 1-smoothstep(.01,.13,abs(dot(Parameters.TangentToWorld[2],Eye)));",
        1,Eye=node("CameraVectorWS"))
    detail=custom(title,shader(source),4,Grazing=path_variant(angle,constant(0)),**inputs)
    # One evaluation of the wave spectrum supplies different bandwidths
    # for reflected and transmitted light, including the offshore join.
    bend=u.CustomOutput()
    bend.set_editor_properties(dict(output_name="WaterBend",output_type=u.CustomMaterialOutputType.CMOT_FLOAT3))
    outputs=[bend]
    if source=="WaterNormal":
        # Foam needs the wave face, before the shorter ripple bands.
        slope=u.CustomOutput()
        slope.set_editor_properties(dict(output_name="FoamSlope2",output_type=u.CustomMaterialOutputType.CMOT_FLOAT1))
        outputs.append(slope)
    detail.set_editor_property("additional_outputs",outputs)
    normal=custom("Ripple normal","return D.xyz;",D=detail)
    link(normal,mp.MP_NORMAL)
    project_bed((detail,"WaterBend"),
        TankEdges=tank_edges() if source=="WaterNormal" else constant(0),
        Field=inputs["Field"],Coord=inputs["Coord"],Pitch=inputs["Pitch"])
    return detail

def surface_roughness(detail,foam=None):
    # The material roughness is the square root of the GGX width. Transfer
    # a fraction of lost slope variance into the squared width.
    rough=custom("Filtered microsurface",
        "return sqrt(sqrt(.000019+.28*D.w))+.42*F;",1,D=detail,F=foam or constant(0))
    link(rough,mp.MP_ROUGHNESS)

def project_bed(bend,composited=False,**inputs):
    mat.set_editor_property("refraction_method",u.RefractionMode.RM_2D_OFFSET)
    code=shader("Refraction")
    if composited:
        code="#define OPENWATER_COMPOSITED 1\n"+code+"\n#undef OPENWATER_COMPOSITED"
    offset=custom("Bed projection",code,2,Bend=bend,ToEye=node("CameraVectorWS"),
                  Z=node("PixelDepth"),Amount=refraction_strength(),Size=node("ViewSize"),**inputs)
    link(offset,mp.MP_REFRACTION)

def portable_refraction(normal,depth):
    # Match the same screen fraction at different resolutions. Single Layer
    # Water also tests depth against the opaque geometry behind the surface.
    mat.set_editor_property("refraction_method",u.RefractionMode.RM_PIXEL_NORMAL_OFFSET)
    amount=refraction_strength()
    offset=custom("Depth weighted refraction",shader("PortableRefraction"),
        1,N=normal,Depth=depth,Amount=amount,Size=node("ViewSize"))
    link(offset,mp.MP_REFRACTION)

def path_variant(normal,path):
    switch=node("PathTracingQualitySwitch")
    link(normal,switch,"Normal")
    link(path,switch,"PathTraced")
    return switch

def finish_water(scatter,absorb,transmission,foam=None,surface=False,bubbles=None):
    # Build the inputs first. The editor compiles intermediate graphs and
    # rejects an empty Single Layer Water output even under Default Lit.
    def coefficient(name,value):
        return node("VectorParameter",parameter_name=name,default_value=u.LinearColor(*value,1))
    inputs=dict(ScatteringCoefficients=coefficient("ScatteringCoefficients",scatter),
                AbsorptionCoefficients=coefficient("AbsorptionCoefficients",absorb),
                ColorScaleBehindWater=transmission,PhaseG=constant(.24))
    if bubbles:
        # Bubbles always need the refracted path. Where the water's own
        # correction is on, it scales the sum below, so apply it once.
        real=custom("Refracted path past bubbles",shader("RefractedPath"),1,ToEye=node("CameraVectorWS"),Enabled=constant(1))
        real=custom("Correct the bubble path once","return Enabled<.5 ? Path : 1;",1,Path=real,
            Enabled=node("ScalarParameter",parameter_name="RefractedPath",default_value=0.))
        bubbles=dict(bubbles,Path=path_variant(real,constant(1)))
        inputs["ScatteringCoefficients"]=custom("Submerged bubbles",shader("BubbleScatter"),S=inputs["ScatteringCoefficients"],
            Gain=node("ScalarParameter",parameter_name="BubbleScatter",default_value=1.),**bubbles)
    if foam is not None:
        # The UE 5.9 path tracer treats the surface as a refractive medium.
        # Use advected foam to scatter light near the crest in that pass.
        base=inputs["ScatteringCoefficients"]
        gain=node("ScalarParameter",parameter_name="PathFoamScatter",default_value=.045)
        air=custom("Aerated water","return S+saturate(Gain)*F*F;",S=base,F=foam,Gain=gain)
        inputs["ScatteringCoefficients"]=path_variant(base,air)
    if surface:
        # The path tracer follows refracted rays itself, so it needs no scale.
        path=custom("Refracted path to the bed",shader("RefractedPath"),1,ToEye=node("CameraVectorWS"),
            Enabled=node("ScalarParameter",parameter_name="RefractedPath",default_value=0.))
        for pin in ("ScatteringCoefficients","AbsorptionCoefficients"):
            base=inputs[pin]
            inputs[pin]=custom("Per centimetre of measured path","return K*Path;",K=base,Path=path_variant(path,constant(1)))
    output=node("SingleLayerWaterMaterialOutput")
    for pin,source in inputs.items():
        link(source,output,pin)
    mat.set_editor_property("shading_model",u.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    finish()

def rain_rate():
    return node("ScalarParameter",parameter_name="RainMmPerHour",default_value=0)

def portable(distortion=False):
    begin("M_OpenWaterBend" if distortion else "M_OpenWaterPortable",plugin)
    if distortion:
        # The fallback cannot refract opaque scene color itself. Contribute
        # the same ripple spectrum to distortion without shading the water twice.
        mat.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
            shading_model=u.MaterialShadingModel.MSM_UNLIT,
            translucency_pass=u.MaterialTranslucencyPass.MTP_BEFORE_DOF,
            refraction_coverage_mode=u.RefractionCoverageMode.RCM_COVERAGE_IGNORED))
    else:
        mat.set_editor_property("blend_mode",u.BlendMode.BLEND_MASKED)
    # Preserve UVs through the sub-centimetre noise and the 32 s wind loop.
    mat.set_editor_property("float_precision_mode",u.MaterialFloatPrecisionMode.MFPM_FULL)
    uv=node("TextureCoordinate")
    state=node("VertexColor")
    detail=custom("Vertex flow and ripples",shader("PortableWater"),4,State=state,RainRate=rain_rate(),
        Memory=constant(0) if distortion else (state,"A"),UV=uv,
        Extent=node("VectorParameter",parameter_name="ExtentMetres",default_value=u.LinearColor(16,12,0,1)),
        Clock=node("ScalarParameter",parameter_name="WaterTime",default_value=0),
        WindHeight=node("ScalarParameter",parameter_name="WindHeightMetres",default_value=0))
    if not distortion:
        link(custom("Wet edge","return saturate(A*(255./127.));",1,A=(state,"A")),mp.MP_OPACITY_MASK)
    normal=custom("Ripple normal","return D.xyz;",D=detail)
    link(normal,mp.MP_NORMAL)
    depth=custom("Water depth","return .5*S.r;",1,S=state)
    if distortion:
        project_bed(normal,composited=True,Depth=depth)
        link(constant(0),mp.MP_OPACITY)
        link(constant((0,0,0)),mp.MP_EMISSIVE_COLOR)
        finish()
        return
    portable_refraction(normal,depth)
    film=custom("Continuous film","return smoothstep(.0002,.034,Depth);",1,Depth=depth)
    # Bubbles under a raft still scatter light between surface patches.
    cloud=custom("Entrained air","""
#if SHADING_PATH_MOBILE
float amount=saturate((Memory*255-127)/128);
return smoothstep(.35,.76,amount)*F;
#else
return 0;
#endif
""",1,F=film,Memory=(state,"A"))
    link(custom("Foam tint","return lerp(float3(.025,.054,.063)*Air,float3(.34,.408,.423),D.w);",D=detail,Air=cloud),mp.MP_BASE_COLOR)
    link(custom("Surface opacity","return lerp(.022*F+.71*D.w,.958+.032*D.w,Air);",1,D=detail,F=film,Air=cloud),mp.MP_OPACITY)
    link(custom("Surface roughness","""
float rough=.085+.39*D.w;
#if SHADING_PATH_MOBILE && !MOBILE_SINGLELAYERWATER_FALLBACK
// Estimate the variance of a linear slope over the pixel. Add it to
// squared GGX width, retaining a sharp sun glint on the wave face.
float2 dx=ddx(D.xy),dy=ddy(D.xy);
float variance=(dot(dx,dx)+dot(dy,dy))/12.;
float filtered=sqrt(sqrt(.085*.085*.085*.085+variance));
rough=max(rough,min(filtered,.13));
#endif
return lerp(.92,rough,F);
""",1,D=detail,F=film),mp.MP_ROUGHNESS)
    link(custom("Wet reflection","return .255*F;",1,F=film),mp.MP_SPECULAR)
    finish_water((.00028,.00082,.00072),(.008,.0037,.0047),constant((1.,1.,1.)),surface=True)

def water_field(placeholder,uv):
    field=node('TextureObjectParameter',parameter_name="WaterField",texture=placeholder,sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    pitch=node("ScalarParameter",parameter_name="CellMetres",default_value=0.1)
    clock=node("ScalarParameter",parameter_name="WaterTime",default_value=0.0)
    params=dict(Field=field,Coord=uv,Pitch=pitch,Clock=clock)
    wind=wind_waves(params)
    state=custom("Depth and current","return Texture2DSampleLevel(Field,FieldSampler,Coord,0);",4,Field=field,Coord=uv)
    return params,wind,state

def sides():
    begin("M_OpenWaterSides",plugin)
    mat.set_editor_property("blend_mode",u.BlendMode.BLEND_MASKED)
    profile=node("TextureCoordinate")
    uv=node("TextureCoordinate",coordinate_index=1)
    _,wind,state=water_field(lib.load_asset(plugin+"/RT_Field"),uv)
    # The upper row uses exactly the surface displacement, including wind.
    # The lower row tracks edits to the bed even between mesh rebuilds.
    offset=custom("Wetted perimeter in cm","return float3(0,0,100*((S.x+S.w+Wind.z)*P.x+S.w*(1-P.x)-P.y));",
                  S=state,Wind=wind,P=profile)
    link(offset,mp.MP_WORLD_POSITION_OFFSET)
    link(custom("Wet edge","return saturate(S.x*2000);",1,S=state),mp.MP_OPACITY_MASK)
    link(constant((0,0,0)),mp.MP_BASE_COLOR)
    link(constant(.018),mp.MP_OPACITY)
    link(constant(.095),mp.MP_ROUGHNESS)
    link(constant(.255),mp.MP_SPECULAR)
    # A thin dark band where water turns up the glass. Fade subpixel
    # bands and shallow films. This is an optical treatment only.
    meniscus=custom("Contact with glass","""
float d=(1-P.x)*max(S.x,0);
float pixel=max(.00001,fwidth(d));
float film=smoothstep(.002,.014,S.x)*saturate(.002/pixel);
float lineWeight=1-smoothstep(.0006,.0024+.47*pixel,d);
return (1-.48*film*lineWeight).xxx;
""",P=profile,S=state)
    finish_water((.00028,.00082,.00072),(.008,.0037,.0047),meniscus)

def water():
    begin("M_OpenWater",plugin)
    mat.set_editor_property("blend_mode",u.BlendMode.BLEND_MASKED)
    placeholder=asset(plugin,'RT_Field',u.TextureRenderTarget2D,u.TextureRenderTargetFactoryNew())
    if placeholder.get_editor_property("render_target_format") != u.TextureRenderTargetFormat.RTF_RGBA32F or placeholder.get_editor_property("size_x") != 8 or placeholder.get_editor_property("size_y") != 8:
        placeholder.set_editor_properties(dict(size_x=8,size_y=8,render_target_format=u.TextureRenderTargetFormat.RTF_RGBA32F))
        lib.save_loaded_asset(placeholder,False)
    uv=node("TextureCoordinate")
    params,wind,state=water_field(placeholder,uv)
    pitch,clock=params["Pitch"],params["Clock"]
    lift=custom("Free surface in cm","return float3(0,0,100*(S.x+S.w+Wind.z));",S=state,Wind=wind)
    link(lift,mp.MP_WORLD_POSITION_OFFSET)
    link(custom("Shoreline","return saturate(S.x*2000);",1,S=state),mp.MP_OPACITY_MASK)
    history=node('TextureObjectParameter',parameter_name="SurfaceHistory",texture=placeholder,sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    air=node('TextureObjectParameter',parameter_name="EntrainedAir",texture=placeholder,sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    detail=interface("Flow-driven wave slopes","WaterNormal",Wind=wind,RainRate=rain_rate(),**params)
    foam=custom("Advected whitewater",shader("Foam"),1,S=state,History=history,Air=air,
                Coord=uv,Pitch=pitch,Clock=clock,Slope2=(detail,"FoamSlope2"))
    link(custom("Surface froth","return F * float3(.34,.408,.423);",F=foam),mp.MP_BASE_COLOR)
    link(custom("Interface coverage","return .018+.73*F;",1,F=foam),mp.MP_OPACITY)
    surface_roughness(detail,foam)
    # Fade the path tracer's abrupt air-water boundary into wet sand over
    # the last 5 mm. Keep the real-time water's interface unchanged.
    specular=constant(.255)
    film=custom("Shallow reflection","return F0*smoothstep(0,.005,S.x);",1,F0=specular,S=state)
    link(path_variant(specular,film),mp.MP_SPECULAR)
    color=node("VectorParameter",parameter_name="ColorScaleBehindWater",default_value=u.LinearColor(1,1,1,1))
    axis=node("VectorParameter",parameter_name="DomainX",default_value=u.LinearColor(1,0,0,1))
    transmission=custom("Ripple focusing",shader("Caustic"),Base=color,S=state,Axis=axis,
                        ToEye=node("CameraVectorWS"),**params,**caustics())
    finish_water((.00028,.00082,.00072),(.008,.0037,.0047),transmission,foam,surface=True,
        bubbles=dict(Air=air,Coord=uv,Cell=state,Pitch=pitch,Clock=clock,Slope2=(detail,"FoamSlope2")))

def completed_age(parameter, cpu=None):
    history=node('TextureObjectParameter',parameter_name="SurfaceHistory",
        texture=lib.load_asset(plugin+"/RT_Field"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    clock=node("ScalarParameter",parameter_name=parameter,default_value=1.)
    expr="return Clock+min(0,Texture2DSampleLevel(History,HistorySampler,float2(.5,.5),0).a);"
    if cpu is None:
        return custom("Completed emission time",expr,1,Clock=clock,History=history)
    return custom("Completed emission time","""
#if SHADING_PATH_MOBILE
return Clock;
#else
if (Mid.a>0) return Clock;
"""+expr+"\n#endif",1,Clock=clock,History=history,Mid=cpu)

def pour_inputs():
    dims=node("VectorParameter",parameter_name="SheetDimensions",default_value=u.LinearColor(1,.75,.1,1))
    duration=node("ScalarParameter",parameter_name="PourDuration",default_value=60.)
    water=node('TextureObjectParameter',parameter_name="WaterField",
        texture=lib.load_asset(plugin+"/RT_Field"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    plane=node("ScalarParameter",parameter_name="ReceiverZ",default_value=0.)
    def pool(name):
        return node("VectorParameter",parameter_name="Pool"+name,default_value=u.LinearColor(0,0,0,0)),"RGBA"
    mid=pool("Mid")
    age=completed_age("PourAge",mid)
    contact=custom("Live receiving surface","""
#if !SHADING_PATH_MOBILE
if (Mid.a<=0)
{
    float4 c=Texture2DSampleLevel(Field,FieldSampler,saturate(UV),0);
    return c.r>.001 ? float3(c.yz,max(0,c.r+c.a-Plane)) : float3(0,0,0);
}
#endif
float side=clamp((UV.y-Left.a)*Mid.a,-1,1);
return lerp(Mid.rgb,side<0 ? Left.rgb : Right.rgb,abs(side));
""",Field=water,Plane=plane,UV=node("TextureCoordinate",coordinate_index=1),
        Mid=mid,Left=pool("Left"),Right=pool("Right"))
    return dict(Age=age,Dims=(dims,"RGBA"),Duration=duration,Pool=contact)

def sheet():
    begin("M_OpenWaterSheet",plugin)
    mat.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_MASKED,two_sided=True))
    mat.set_editor_property("has_pixel_animation",True)
    # The release time can exceed the range of a half-precision noise lookup.
    mat.set_editor_property("float_precision_mode",u.MaterialFloatPrecisionMode.MFPM_FULL)
    inputs=pour_inputs()
    coord=node("TextureCoordinate")
    film=custom("Falling strands",shader("Pour"),4,Coord=coord,**inputs)
    motion=custom("Launch variation",shader("PourMotion"),
        Coord=coord,Age=inputs["Age"],Dims=inputs["Dims"])
    link(link(motion,node('Transform')),mp.MP_WORLD_POSITION_OFFSET)
    tint=node("VectorParameter",parameter_name="SheetTint",default_value=u.LinearColor(.04,.18,.19,1))
    link(custom("Aerated sheet","return lerp(.37*Tint,float3(.33,.37,.39),F.x);",F=film,Tint=tint),mp.MP_BASE_COLOR)
    link(custom("Internal scattering","return .033*Tint+.037*F.x;",F=film,Tint=tint),mp.MP_EMISSIVE_COLOR)
    link(custom("Strand roughness","return .126+.225*F.x+.42*saturate(F.y);",1,F=film),mp.MP_ROUGHNESS)
    link(custom("Strand coverage","return step(0.,F.y);",1,F=film),mp.MP_OPACITY_MASK)
    link(custom("Strand slopes","return normalize(float3(F.zw,1));",F=film),mp.MP_NORMAL)
    link(constant(.28),mp.MP_SPECULAR)
    finish()

def breakers():
    begin("M_OpenWaterBreakers",plugin)
    mat.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
        shading_model=u.MaterialShadingModel.MSM_DEFAULT_LIT,two_sided=True,
        translucency_lighting_mode=u.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL))
    field=node("TextureObjectParameter",parameter_name="BreakField",
        texture=lib.load_asset(plugin+"/RT_Field"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    draw=node("TextureCoordinate",coordinate_index=1)
    coord=node("TextureCoordinate")
    state=custom("Parcel position and age",
        "return Texture2DSampleLevel(Field,FieldSampler,Draw,0);",4,Field=field,Draw=draw)
    motion=custom("Velocity and site seed","""
uint w,h;
Field.GetDimensions(w,h);
return Texture2DSampleLevel(Field,FieldSampler,Draw+float2(rcp(float(w)),0),0);
""",4,Field=field,Draw=draw)
    position=link(custom("Position in cm","return 100*P.xyz;",P=state),node("Transform"))
    velocity=link(custom("Tangent","return V.xyz;",V=motion),node("Transform"))
    eye=link(node("CameraPositionWS"),node("Subtract"),"A")
    link(node("WorldPosition"),eye,"B")
    offset=custom("Follow the falling crest",shader("BreakerMotion"),Eye=eye,State=state,Motion=motion,
        Position=position,Velocity=velocity,UV=coord,Pitch=node("ScalarParameter",parameter_name="CellMetres",default_value=.1))
    link(offset,mp.MP_WORLD_POSITION_OFFSET)
    info=link(custom("Stable breakup","return float3(V.w,P.w,V.z);",3,V=motion,P=state),node("VertexInterpolator"))
    link(custom("Aerated lip and beads",shader("BreakerSpray"),1,UV=coord,Info=info),mp.MP_OPACITY)
    tint=custom("Entrained air","""
float up=saturate(.5+.22*Info.z);
float3 crest=lerp(float3(.22,.46,.59),float3(.51,.69,.83),smoothstep(.015,.16,Info.y));
return crest*lerp(.76,1.35,up)*lerp(.62,1.14,Info.x);
""",Info=info)
    link(tint,mp.MP_BASE_COLOR)
    link(custom("Scatter","return float3(.36,.47,.55)*Tint;",Tint=tint),mp.MP_EMISSIVE_COLOR)
    link(constant(.44),mp.MP_ROUGHNESS)
    finish()

def spray(wake=False):
    begin("M_OpenWaterWakeSpray" if wake else "M_OpenWaterSpray",plugin)
    # The mist carries diffuse skylight and samples the translucency lighting
    # volume. Keep the existing wake material independent of the waterfall.
    if wake:
        mat.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
            shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True))
    else:
        mat.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
            shading_model=u.MaterialShadingModel.MSM_DEFAULT_LIT,two_sided=True,
            translucency_lighting_mode=u.TranslucencyLightingMode.TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL))
    seed=node("VertexColor")
    coord=node("TextureCoordinate")
    if wake:
        field=node("TextureObjectParameter",parameter_name="WaterField",
            texture=lib.load_asset(plugin+"/RT_Field"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
        def param(name,default):
            return node("VectorParameter",parameter_name=name,default_value=u.LinearColor(*default)), "RGBA"
        flight=custom("Bow and stern spray",shader("WakeSpray"),4,Seed=seed,Field=field,
            Track=param("WakeTrack",(.25,.5,1,0)),Shape=param("WakeShape",(2.4,1,.24,4)),
            Age=completed_age("WakeAge"),Pitch=node("ScalarParameter",parameter_name="CellMetres",default_value=.1),
            Duration=node("ScalarParameter",parameter_name="WakeDuration",default_value=2.))
    else:
        flight=custom("Ballistic spray",shader("Spray"),4,Seed=seed,Impact=(seed,"A"),
                      UV=coord,**pour_inputs())
    local=custom("Ballistic offset","return F.xyz;",F=flight)
    drift=link(local,node("Transform"))
    eye=link(node("CameraPositionWS"),node("Subtract"),"A")
    link(node("WorldPosition"),eye,"B")
    # Keep splashes from filling the view with large round cards in the
    # last few metres of the approach. Mist spans a wider angle.
    radius="F.w" if wake else "min(F.w,length(Eye-Travel)*lerp(.0028,.106,step(.5,Seed.b)))"
    aspect="1.57" if wake else "1.1+.61*Seed.g"
    offset=custom("Face the view",f"""
float3 ray=normalize(Eye-Travel);
float3 right=normalize(cross(ray,abs(ray.z)>.99 ? float3(0,1,0) : float3(0,0,1)));
float3 up=cross(right,ray);
float2 p=2*UV-1;
return Travel+{radius}*(p.x*right+p.y*up*lerp({aspect},1,step(.5,Seed.b)));
""",Eye=eye,Travel=drift,F=flight,UV=coord,Seed=seed)
    link(offset,mp.MP_WORLD_POSITION_OFFSET)
    if not wake:
        spray=custom("Mist and glints",shader("SprayLight"),4,UV=coord,Seed=seed,Impact=(seed,"A"))
        link(custom("Optical density","return S.a;",1,S=spray),mp.MP_OPACITY)
        link(custom("Scattered light","return S.rgb;",S=spray),mp.MP_BASE_COLOR)
        link(custom("Environment","return .39*S.rgb;",S=spray),mp.MP_EMISSIVE_COLOR)
        link(constant(.52),mp.MP_ROUGHNESS)
        finish()
        return
    link(custom("Soft droplets","""
float2 p=UV*2-1;
float r=saturate(1-dot(p,p));
return r*lerp(.44,.042*r,step(.5,Seed.b));
""",1,UV=coord,Seed=seed),mp.MP_OPACITY)
    link(custom("Spray light","return float3(.88,.95,1)*lerp(.84,.51,step(.5,Seed.b));",Seed=seed),mp.MP_EMISSIVE_COLOR)
    finish()

def shallow_light(p,stone):
    field=node("TextureObjectParameter",parameter_name="WaterField",
        texture=lib.load_asset(plugin+"/RT_Field"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    solar=node("VectorParameter",parameter_name="ShallowSunTime",default_value=u.LinearColor(0,0,-1,-1))
    return custom("Light through shallows",shader("PortableShallows"),4,P=p,Field=field,
                  Solar=(solar,"RGBA"),Stone=constant(float(stone)))


def shore():
    begin("M_Sand")
    p=node("WorldPosition")
    history=node("TextureObjectParameter",parameter_name="SurfaceHistory",
        texture=lib.load_asset(plugin+"/RT_Field"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    bed=shallow_light(p,False)
    submerged=custom("Water above sand","return B.w;",1,B=bed)
    # Domain and shore grid share a fixed 24 m by 18 m footprint in this host.
    coords=custom("Beach grain","""
float2 uv=P.xy/154+B.xy;
return uv+.067*sin(1.06*uv.yx+.22*cos(uv))+.031*sin(uv*2.25);
""",2,P=p,B=bed)
    def sand(suffix,sampler,uv):
        texture=lib.load_asset(scans+"coast_sand_01_"+suffix)
        return link(uv,node("TextureSample",texture=texture,sampler_type=sampler),"UVs")
    grain=sand("D",st.SAMPLERTYPE_COLOR,coords)
    variation=sand("D",st.SAMPLERTYPE_COLOR,custom("Broad color","return (P.xy+float2(71,13))/645;",2,P=p))
    normal=sand("N",st.SAMPLERTYPE_NORMAL,coords)
    rough=sand("R",st.SAMPLERTYPE_LINEAR_COLOR,coords)
    wet=custom("Draining beach",shader("WetSand"),1,P=p,History=history,N=normal)
    link(custom("Damp grain","""
float3 base=lerp(D,B,.18)*float3(1.58,1.43,1.28);
return base*lerp(1,.42,W)*Light.z;
""",D=grain,B=variation,W=wet,Light=bed),mp.MP_BASE_COLOR)
    # A wet film glints in air. Under water the visible interface already carries that reflection.
    link(custom("Film smoothness","return lerp(clamp(R.x,.65,.94),.135+.08*R.x,W*W*(1-D));",
        1,R=rough,W=wet,D=submerged),mp.MP_ROUGHNESS)
    link(custom("Submerged response","return lerp(.45,.025,D);",1,D=submerged),mp.MP_SPECULAR)
    link(custom("Sand normals","return normalize(float3(N.xy*lerp(.68,.23,W),N.z));",N=normal,W=wet),mp.MP_NORMAL)
    finish()

def sunset():
    begin("M_Sunset")
    mat.set_editor_properties(dict(shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True,is_sky=True))
    sky=node("TextureSample",texture=lib.load_asset(scans+"qwantani_sunset_puresky"),sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)
    direction=custom("Sun bearing","""
float3 d=-V;
float a=radians(Rotation);
return float3(cos(a)*d.x-sin(a)*d.y,sin(a)*d.x+cos(a)*d.y,d.z);
""",V=node("CameraVectorWS"),Rotation=node("ScalarParameter",parameter_name="Rotation",default_value=165))
    link(direction,sky,"UVs")
    link(custom("Sky luminance","return min(90,C*Gain);",C=sky,
        Gain=node("ScalarParameter",parameter_name="SkyGain",default_value=.14)),mp.MP_EMISSIVE_COLOR)
    finish()

def water_texture(label):
    return node("TextureObjectParameter",parameter_name=label,texture=lib.load_asset(plugin+"/RT_Field"),
                sampler_type=st.SAMPLERTYPE_LINEAR_COLOR)

def water_vector(label,rgb):
    return node("VectorParameter",parameter_name=label,default_value=u.LinearColor(*rgb,1))

def submerged():
    begin("M_OpenWaterSubmerged",plugin)
    mat.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
        shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True,disable_depth_test=True,
        translucency_pass=u.MaterialTranslucencyPass.MTP_BEFORE_DOF))
    layer=custom("Submerged translucency",shader("Submerged"),4,
        GNormal=node("SceneTexture",scene_texture_id=u.SceneTextureId.PPI_WORLD_NORMAL),
        Before=water_texture("BeforeWater"),Field=water_texture("WaterField"),
        Pitch=node("ScalarParameter",parameter_name="CellMetres",default_value=.0625),
        Axis=water_vector("DomainX",(1,0,0)),Origin=water_vector("DomainOrigin",(0,0,0)),
        OriginLow=water_vector("DomainOriginLow",(0,0,0)),
        Absorb=water_vector("AbsorptionCoefficients",(.008,.0037,.0047)),
        Scatter=water_vector("ScatteringCoefficients",(.00028,.00082,.00072)),
        TankEdges=tank_edges(),Amount=refraction_strength(),Z=node("PixelDepth"),Surface=node("SceneDepth"),
        WindHeight=node("ScalarParameter",parameter_name="WindHeightMetres",default_value=0.),
        Clock=node("ScalarParameter",parameter_name="WaterTime",default_value=0.),
        ToEye=node("CameraVectorWS"),UV=node("TextureCoordinate"),
        Mask=node("TextureObjectParameter",parameter_name="LayerTexture",
            texture=lib.load_asset("/Engine/EngineResources/WhiteSquareTexture"),sampler_type=st.SAMPLERTYPE_COLOR),
        Scale=node("ScalarParameter",parameter_name="LayerUVScale",default_value=1.),
        Tint=water_vector("LayerTint",(1,1,1)),
        Opacity=node("ScalarParameter",parameter_name="LayerOpacity",default_value=.5))
    # The depth extension only runs on desktop deferred. Select the whole
    # branch here so a forward cook never compiles the world-normal input.
    supported=node("ShadingPathSwitch")
    link(custom("Inactive layer","return 0;",4),supported,"Default")
    link(layer,supported,"Deferred")
    layer=supported
    link(custom("Transmitted opacity","return L.w;",1,L=layer),mp.MP_OPACITY)
    link(custom("Attenuated color","return L.xyz;",3,L=layer),mp.MP_EMISSIVE_COLOR)
    finish()

def transmission():
    # The same RGBA image as the opt-in layer with two stock depth paths.
    for solid in (False,True):
        begin("M_TransmissionSolid" if solid else "M_TransmissionStandard")
        mat.set_editor_properties(dict(shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True,
            blend_mode=u.BlendMode.BLEND_MASKED if solid else u.BlendMode.BLEND_TRANSLUCENT))
        if not solid:
            mat.set_editor_property("translucency_pass",u.MaterialTranslucencyPass.MTP_BEFORE_DOF)
        layer=custom("Marker", """
float2 q=.5+(UV-.5)*Scale;
float4 c=Texture2DSample(Map,MapSampler,saturate(q));
return float4(c.rgb*Tint.rgb,all(abs(q-.5)<=.5) ? c.a*Alpha : 0);
""",4,UV=node("TextureCoordinate"),
            Map=node("TextureObjectParameter",parameter_name="LayerTexture",
                texture=lib.load_asset("/Engine/EngineResources/WhiteSquareTexture"),sampler_type=st.SAMPLERTYPE_COLOR),
            Tint=water_vector("LayerTint",(1,.018,.05)),
            Scale=node("ScalarParameter",parameter_name="LayerUVScale",default_value=1.),
            Alpha=constant(1. if solid else .68))
        link(custom("Marker RGB","return L.rgb;",3,L=layer),mp.MP_EMISSIVE_COLOR)
        link(custom("Marker alpha","return L.w;",1,L=layer),mp.MP_OPACITY_MASK if solid else mp.MP_OPACITY)
        finish()

def underwater(portable_view=False):
    begin("M_OpenWaterPortableView" if portable_view else "M_OpenWaterUnderwater",plugin)
    mat.set_editor_properties(dict(material_domain=u.MaterialDomain.MD_POST_PROCESS, is_blendable=False,
        blendable_location=u.BlendableLocation.BL_SCENE_COLOR_BEFORE_BLOOM))
    if portable_view:
        # Keep the near plane and ray traversal in float on mobile GPUs.
        mat.set_editor_property("float_precision_mode",u.MaterialFloatPrecisionMode.MFPM_FULL)
    field=water_texture("WaterField")
    pitch=node("ScalarParameter",parameter_name="CellMetres",default_value=.0625)
    clock=node("ScalarParameter",parameter_name="WaterTime",default_value=0.)
    axis=water_vector("DomainX",(1,0,0))
    near=custom("Near plane in simulation coordinates",shader("ViewRay"),
        Axis=axis,Origin=water_vector("DomainOrigin",(0,0,0)),OriginLow=water_vector("DomainOriginLow",(0,0,0)),
        ToEye=node("CameraVectorWS"),Field=field,Pitch=pitch)
    wind=node("ScalarParameter",parameter_name="WindHeightMetres",default_value=0.)
    scene=node("SceneTexture",scene_texture_id=u.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    name="PortableUnderwater" if portable_view else "Underwater"
    extras={} if portable_view else dict(History=water_texture("SurfaceHistory"),**caustics())
    image=custom("Waterline and extinction",shader(name),Scene=scene,
        ZBuffer=node("SceneTexture",scene_texture_id=u.SceneTextureId.PPI_SCENE_DEPTH),
        ToEye=node("CameraVectorWS"),Axis=axis,Point=near,
        Grain=node("TextureObjectParameter",parameter_name="BedAlbedo",
            texture=lib.load_asset("/Engine/EngineResources/DefaultTexture"),sampler_type=st.SAMPLERTYPE_COLOR),
        BedTile=node("ScalarParameter",parameter_name="BedTileMetres",default_value=0),
        BedGain=node("ScalarParameter",parameter_name="BedBrightness",default_value=1),
        Field=field,Pitch=pitch,WindHeight=wind,Clock=clock,
        Absorb=water_vector("AbsorptionCoefficients",(.008,.0037,.0047)),
        Scatter=water_vector("ScatteringCoefficients",(.00028,.00082,.00072)),**extras)
    if not portable_view:
        # Unreal checks custom node scene texture references even inside
        # preprocessor guards. Only the resident view needs the GBuffer.
        output=node("FeatureLevelSwitch")
        link(image,output,"Default")
        link(scene,output,"ES3_1")
        image=output
    link(image,mp.MP_EMISSIVE_COLOR)
    finish()

def offshore():
    begin("M_Offshore")
    mat.set_editor_property("blend_mode",u.BlendMode.BLEND_OPAQUE)
    placeholder=lib.load_asset(plugin+"/RT_Field")
    params=dict(Field=node('TextureObjectParameter',parameter_name="WaterField",texture=placeholder,
                           sampler_type=st.SAMPLERTYPE_LINEAR_COLOR),
                Coord=node('TextureCoordinate'),
                Pitch=node("ScalarParameter",parameter_name="CellMetres",default_value=.0625),
                Clock=node("ScalarParameter",parameter_name="WaterTime",default_value=0.0))
    code=shader("Offshore")
    wind=wind_waves(params)
    swell=custom("Continue the boundary height",code,Footprint=constant(0),**params)
    link(custom("Wave height in cm","return float3(0,0,100*(S.z+Wind.z));",S=swell,Wind=wind),mp.MP_WORLD_POSITION_OFFSET)
    footprint=custom("Pixel span","float2 p=UV*float2(24,18); return max(length(ddx(p)),length(ddy(p)));",1,UV=params["Coord"])
    detail=custom("Filtered swell",code,Footprint=footprint,**params)
    normal=interface("Offshore normals","OffshoreNormal",S=detail,Wind=wind,**params)
    surface_roughness(normal)
    link(constant(.018),mp.MP_OPACITY)
    link(constant(.255),mp.MP_SPECULAR)
    link(constant((0.,0.,0.)),mp.MP_BASE_COLOR)
    finish_water((.00031,.0012,.0014),(.009,.003,.0022),constant((1.,1.,1.)))

selection=os.environ.get("OPENWATER_MATERIALS","all")
builders={"preview":preview,"water":water,"sides":sides,"portable":portable,"bend":lambda: portable(True),"underwater":underwater,"portableview":lambda: underwater(True),"submerged":submerged,"transmission":transmission,"launch":launch,"buoy":buoy,"cedar":cedar,"window":window,"sheet":sheet,"spray":spray,"wakespray":lambda: spray(True),"breakers":breakers,"creek":scene,"gorge":lambda: scene("Falls"),"reef":lambda: scene("Reef"),"shore":shore,"offshore":offshore,"sunset":sunset}
if selection=="all":
    for build in builders.values():
        build()
else:
    for component in selection.split(","):
        builders[component]()
print("OW_MATERIALS_COMPLETE")
