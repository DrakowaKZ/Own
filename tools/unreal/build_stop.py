"""Builds the bus stop inside Unreal Engine 5.9 from the files of export_scene.py. Runs in the editor's Python:
UnrealEditor-Cmd.exe StopTrial.uproject -ExecutePythonScript="build_stop.py <folder with scene.json> [steps]" -unattended -nosplash
steps: textures,materials,meshes,level (all by default). The last lines of the log say BUILD OK or list the problems."""
import json, sys
from pathlib import Path
import unreal

SOURCE = Path(sys.argv[1])
STEPS = (sys.argv[2] if len(sys.argv) > 2 else 'textures,materials,meshes,level').split(',')
ROOT, LEVEL = '/Game/Stop', '/Game/Stop/Stop'
S = json.loads((SOURCE / 'scene.json').read_text())
problems = []
assets, tools, edit = unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.MaterialEditingLibrary
color = lambda c: unreal.LinearColor(*[float(v) for v in c[:3]], 1.0)


def say(*text):
    unreal.log('STOP: ' + ' '.join(map(str, text)))


def problem(*text):
    problems.append(' '.join(map(str, text)))
    unreal.log_warning('STOP PROBLEM: ' + problems[-1])


def set_all(thing, **values):
    for key, value in values.items():
        try:
            thing.set_editor_property(key, value)
        except Exception as e:    # A renamed property must not stop the build
            problem(type(thing).__name__, key, str(e).splitlines()[0])


def load(path):
    asset = assets.load_asset(path) if assets.does_asset_exist(path) else None
    if not asset:
        problem('missing', path)
    return asset


def fresh(name, folder, kind, factory):
    path = f'{folder}/{name}'
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    return tools.create_asset(name, folder, kind, factory)


# ---------------------------------------------------------------- Pictures

def texture_name(file):
    return 'T_' + file.rsplit('.', 1)[0]


def texture(file):
    return load(f'{ROOT}/Textures/{texture_name(file)}')


def import_files(files, folder, options=None):
    """files: (file, name of the asset)"""
    tasks = []
    for file, name in files:
        task = unreal.AssetImportTask()
        set_all(task, filename=str(file), destination_path=folder, destination_name=name, automated=True, replace_existing=True, save=False)
        if options:
            task.set_editor_property('options', options)
        tasks.append(task)
    tools.import_asset_tasks(tasks)
    return tasks


def make_textures():
    import_files([(SOURCE / 'Textures' / f, texture_name(f)) for f in S['textures']], f'{ROOT}/Textures')
    for file, kind in S['textures'].items():
        t = texture(file)
        if not t:
            continue
        compression = {'color': unreal.TextureCompressionSettings.TC_DEFAULT, 'normal': unreal.TextureCompressionSettings.TC_NORMALMAP,
                       'mask': unreal.TextureCompressionSettings.TC_MASKS}[kind]
        # The scans have OpenGL normals, Unreal wants the green channel the other way
        set_all(t, srgb=kind == 'color', compression_settings=compression, flip_green_channel=kind == 'normal' and not file.startswith('plain'),
                virtual_texture_streaming=False)
        if file.startswith('ground_masks'):
            set_all(t, address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP)
        assets.save_loaded_asset(t, False)
    say('textures', len(S['textures']))


# ---------------------------------------------------------------- Materials

P = unreal.MaterialProperty
KIND_OF_SAMPLER = {'color': unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 'normal': unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
                   'mask': unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}


class Graph:
    def __init__(self, name, **settings):
        self.material, self.y = fresh(name, f'{ROOT}/Materials', unreal.Material, unreal.MaterialFactoryNew()), -1200
        set_all(self.material, **settings)

    def node(self, kind, inputs=(), **values):
        self.y += 90
        n = edit.create_material_expression(self.material, getattr(unreal, f'MaterialExpression{kind}'), -900, self.y)
        set_all(n, **values)
        for pin, source in dict(inputs).items():
            self.join(source, n, pin)
        return n

    def join(self, source, target, pin):
        source, output = source if isinstance(source, tuple) else (source, '')
        if not edit.connect_material_expressions(source, output, target, pin):
            problem(self.material.get_name(), 'no pin', pin, 'on', type(target).__name__)

    def out(self, prop, source):
        source, output = source if isinstance(source, tuple) else (source, '')
        if not edit.connect_material_property(source, output, prop):
            problem(self.material.get_name(), 'cannot connect', prop)

    def number(self, name, value):
        return self.node('ScalarParameter', parameter_name=name, default_value=float(value))

    def color(self, name, value):
        return self.node('VectorParameter', parameter_name=name, default_value=color(value))

    def sample(self, name, file, kind, uv, wrap=False):
        more = {'sampler_source': unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS} if wrap else {}
        return self.node('TextureSampleParameter2D', {'UVs': uv}, parameter_name=name, texture=texture(file), sampler_type=KIND_OF_SAMPLER[kind], **more)

    def times(self, a, b):
        return self.node('Multiply', {'A': a, 'B': b})

    def plus(self, a, b):
        return self.node('Add', {'A': a, 'B': b})

    def mix(self, a, b, alpha):
        return self.node('LinearInterpolate', {'A': a, 'B': b, 'Alpha': alpha})

    def done(self):
        edit.layout_material_expressions(self.material)
        edit.recompile_material(self.material)
        assets.save_loaded_asset(self.material, False)
        return self.material


def master(name, mode):
    blend = {'masked': unreal.BlendMode.BLEND_MASKED, 'blend': unreal.BlendMode.BLEND_TRANSLUCENT}.get(mode, unreal.BlendMode.BLEND_OPAQUE)
    g = Graph(name, blend_mode=blend, two_sided=mode in ('masked', 'blend'))
    if mode == 'unlit':
        g.material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    elif mode == 'masked':    # Light shines through the needles and the frost
        g.material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    elif mode == 'blend':
        set_all(g.material, translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    uv = g.times(g.node('TextureCoordinate'), g.node('AppendVector', {'A': g.number('TileU', 1), 'B': g.number('TileV', 1)}))
    glow = g.times(g.sample('Emissive', 'plain_white.png', 'color', uv), g.color('EmissiveColor', (0, 0, 0)))
    g.out(P.MP_EMISSIVE_COLOR, g.times(glow, g.number('Glow', 1)))
    if mode != 'unlit':
        base = g.plus(g.times(g.sample('BaseColor', 'plain_white.png', 'color', uv), g.color('Multiply', (1, 1, 1))), g.color('Plus', (0, 0, 0)))
        g.out(P.MP_BASE_COLOR, base)
        g.out(P.MP_NORMAL, g.sample('Normal', 'plain_normal.png', 'normal', uv))
        g.out(P.MP_ROUGHNESS, g.times((g.sample('RoughnessMap', 'plain_mask.png', 'mask', uv), 'R'), g.number('Roughness', 1)))
        g.out(P.MP_METALLIC, g.times((g.sample('MetallicMap', 'plain_mask.png', 'mask', uv), 'R'), g.number('Metallic', 0)))
        g.out(P.MP_SPECULAR, g.number('Specular', .5))
        if mode == 'masked':
            g.out(P.MP_OPACITY_MASK, (g.sample('Opacity', 'plain_mask.png', 'mask', uv), 'R'))
            set_all(g.material, opacity_mask_clip_value=.38)
            g.out(P.MP_SUBSURFACE_COLOR, g.times(base, g.number('Through', .35)))
        if mode == 'blend':
            g.out(P.MP_OPACITY, g.times((g.sample('Opacity', 'plain_mask.png', 'mask', uv), 'R'), g.number('Clear', 1)))
    return g.done()


def scan_master(name, leaf):
    """A scan with its own pictures and snow on everything that looks to the sky"""
    g = Graph(name, two_sided=leaf)
    if leaf:
        g.material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    uv = g.node('TextureCoordinate')
    normal = g.sample('Normal', 'plain_normal.png', 'normal', uv)
    arm = g.sample('Arm', 'plain_mask.png', 'mask', uv)
    picture = g.sample('BaseColor', 'plain_white.png', 'color', uv)
    base = g.times(g.node('Desaturation', {'': picture, 'Fraction': g.number('Grey', 0)}), g.color('Tint', (1, 1, 1)))
    up = lambda vector: g.node('ComponentMask', {'': vector}, r=False, g=False, b=True, a=False)
    fine = g.node('Transform', {'': normal}, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
                  transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    noise = g.node('Noise', {'Position': g.node('WorldPosition')}, scale=.018, levels=2, output_min=-.3, output_max=.3, turbulence=False,
                   noise_function=unreal.NoiseFunction.NOISEFUNCTION_GRADIENT_TEX)
    look = g.plus(g.mix(up(fine), up(g.node('VertexNormalWS')), g.node('Constant', r=.5)), noise)
    snow = g.times(g.node('SmoothStep', {'Min': g.number('Low', .4), 'Max': g.number('High', .7), 'Value': look}), g.number('Snow', .9))
    color_ = g.mix(base, g.color('SnowColor', (.80, .84, .92)), snow)
    g.out(P.MP_BASE_COLOR, color_)
    g.out(P.MP_NORMAL, g.mix(normal, g.node('Constant3Vector', constant=color((0, 0, 1))), g.times(snow, g.node('Constant', r=.6))))
    g.out(P.MP_ROUGHNESS, g.mix((arm, 'G'), g.node('Constant', r=.68), snow))
    g.out(P.MP_METALLIC, g.times(g.times((arm, 'B'), g.number('Metallic', 0)), g.node('OneMinus', {'': snow})))
    if leaf:
        g.out(P.MP_SUBSURFACE_COLOR, g.times(color_, g.number('Through', .35)))
    return g.done()


def ground_material():
    """Six surfaces mixed by the masks of the map, the big color map shows through"""
    g = Graph('M_ground')
    uv = g.node('TextureCoordinate')
    place = g.node('ComponentMask', {'': g.node('WorldPosition')}, r=True, g=True, b=False, a=False)
    masks = [g.sample(f'Masks{k}', f'ground_masks_{k}.png', 'mask', uv) for k in (0, 1)]
    macro = g.sample('Macro', 'zone1_macro_color.png', 'color', uv)
    total = [None, None, None]
    for k, layer in enumerate(S['layers']):
        weight = (masks[k // 3], 'RGB'[k % 3])
        spot = g.times(place, g.node('Constant2Vector', r=layer['tile'][0] / 100, g=layer['tile'][1] / 100))
        maps, name = layer['textures'], layer['name']
        rough = (g.sample(f'{name}_r', maps['roughness'], 'mask', spot, True), 'R') if 'roughness' in maps else g.number(f'{name}_rough', layer['roughness'])
        parts = (g.mix(macro, g.sample(f'{name}_c', maps['baseColor'], 'color', spot, True), g.number(f'{name}_share', layer['share'])),
                 g.sample(f'{name}_n', maps['normal'], 'normal', spot, True), rough)
        for i, part in enumerate(parts):
            part = g.times(part, weight)
            total[i] = g.plus(total[i], part) if total[i] else part
    for prop, value in zip((P.MP_BASE_COLOR, P.MP_NORMAL, P.MP_ROUGHNESS), total):
        g.out(prop, value)
    return g.done()


def make_materials():
    masters = {mode: master(f'M_{mode}', mode) for mode in ('opaque', 'masked', 'blend', 'unlit')}
    masters.update({mode: scan_master(f'M_{mode}', mode == 'leaf') for mode in ('scan', 'leaf')})
    ground_material()
    for name, m in S['materials'].items():
        i = fresh(f'MI_{name}', f'{ROOT}/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        edit.set_material_instance_parent(i, masters[m['mode']])
        number = lambda key, value: edit.set_material_instance_scalar_parameter_value(i, key, float(value))
        if m['mode'] in ('scan', 'leaf'):
            for key, value in (('Grey', 1 - m['saturation']), ('Snow', m['snow']), ('Low', m['low']), ('High', m['high']), ('Metallic', m['metallic'])):
                number(key, value)
            edit.set_material_instance_vector_parameter_value(i, 'Tint', color(m['tint']))
            for key, pin in (('baseColor', 'BaseColor'), ('normal', 'Normal'), ('arm', 'Arm')):
                edit.set_material_instance_texture_parameter_value(i, pin, texture(m['textures'][key]))
            edit.update_material_instance(i)
            assets.save_loaded_asset(i, False)
            continue
        for key, value in (('TileU', m['tile'][0]), ('TileV', m['tile'][1]), ('Roughness', m['roughness']), ('Metallic', m['metallic']),
                           ('Specular', m['specular']), ('Clear', m['opacity'])):
            number(key, value)
        for key, value in (('Multiply', m['multiply']), ('Plus', m['plus']), ('EmissiveColor', m['emissive'])):
            edit.set_material_instance_vector_parameter_value(i, key, color(value))
        for key, pin in (('baseColor', 'BaseColor'), ('normal', 'Normal'), ('roughness', 'RoughnessMap'), ('metallic', 'MetallicMap'), ('emissive', 'Emissive'), ('opacity', 'Opacity')):
            if key in m['textures']:
                edit.set_material_instance_texture_parameter_value(i, pin, texture(m['textures'][key]))
        if m['two_sided'] and m['mode'] == 'opaque':
            o = i.get_editor_property('base_property_overrides')
            set_all(o, override_two_sided=True, two_sided=True)
            i.set_editor_property('base_property_overrides', o)
        edit.update_material_instance(i)
        assets.save_loaded_asset(i, False)
    say('materials', len(S['materials']) + 7)


# ---------------------------------------------------------------- Models

def quiet_import():
    """Only the geometry: the materials in the files are just names"""
    try:
        pipeline = unreal.InterchangeGenericAssetsPipeline()
        pipeline.get_editor_property('material_pipeline').set_editor_property('import_materials', False)
        pipeline.get_editor_property('material_pipeline').get_editor_property('texture_pipeline').set_editor_property('import_textures', False)
        stack = unreal.InterchangePipelineStackOverride()
        stack.add_pipeline(pipeline)
        return stack
    except Exception as e:
        say('default import settings:', str(e).splitlines()[0])


def make_meshes():
    folder, stage = f'{ROOT}/Meshes', f'{ROOT}/Import'
    if assets.does_directory_exist(folder):
        assets.delete_directory(folder)
    tasks = import_files([(SOURCE / 'Meshes' / f'{n}.glb', f'SM_{n}') for n in S['meshes']], stage, quiet_import())
    unreal.AssetRegistryHelpers.get_asset_registry().wait_for_completion()
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for task, (name, about) in zip(tasks, S['meshes'].items()):
        found = [m for m in (unreal.load_asset(p) for p in task.get_editor_property('imported_object_paths')) if isinstance(m, unreal.StaticMesh)]
        if len(found) != 1:
            problem('model', name, 'gave', len(found), 'meshes')
            continue
        mesh, path = found[0], f'{folder}/SM_{name}'
        if mesh.get_path_name().split('.')[0] != path:
            assets.rename_loaded_asset(mesh, path)
        settings = subsystem.get_lod_build_settings(mesh, 0)
        set_all(settings, use_full_precision_u_vs=True, recompute_normals=False, recompute_tangents=True, generate_lightmap_u_vs=False)
        subsystem.set_lod_build_settings(mesh, 0, settings)
        nanite = mesh.get_editor_property('nanite_settings')
        set_all(nanite, enabled=about['nanite'])
        if name.startswith(('fir', 'feather', 'grass', 'bare', 'bush', 'reeds', 'flying')):    # Thin leaves keep their area far away
            shape = getattr(unreal, 'NaniteShapePreservation', None)
            set_all(nanite, **({'shape_preservation': shape.PRESERVE_AREA} if shape else {'preserve_area': True}))
        subsystem.set_nanite_settings(mesh, nanite, True)
        slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
        if len(slots) != len(about['slots']):
            problem('model', name, 'slots', slots, 'instead of', about['slots'])
        for k, wanted in enumerate(about['slots']):
            index = next((i for i, s in enumerate(slots) if s == wanted), k)
            mesh.set_material(index, load(f'{ROOT}/Materials/' + ('M_ground' if wanted == 'ground' else f'MI_{wanted}')))
        box = mesh.get_bounding_box()
        got = [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]
        if max(abs(a - b) for a, b in zip(got, about['box'][0] + about['box'][1])) > 2:
            problem('model', name, 'box', [round(v) for v in got], 'instead of', about['box'])
        body = mesh.get_editor_property('body_setup')
        if body:
            set_all(body, collision_trace_flag=unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        assets.save_loaded_asset(mesh, False)
    say('models', len(S['meshes']))


# ---------------------------------------------------------------- The level

def make_level():
    levels, actors = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem), unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if assets.does_asset_exist(LEVEL):
        levels.load_level(LEVEL)
        actors.destroy_actors([a for a in actors.get_all_level_actors() if a.get_actor_label().startswith('KD ')])
    else:
        levels.new_level(LEVEL)
    vector = lambda v: unreal.Vector(*[float(q) for q in v])

    def spawn(kind, label, position=(0, 0, 0), rotation=None):
        actor = actors.spawn_actor_from_class(kind, vector(position), rotation or unreal.Rotator())
        actor.set_actor_label('KD ' + label)
        return actor

    for o in S['objects']:
        mesh = load(f"{ROOT}/Meshes/SM_{o['mesh']}")
        if not mesh:
            continue
        turn = unreal.MathLibrary.make_rot_from_xz(vector(o['axis_x']), vector(o['axis_z']))
        a = spawn(unreal.StaticMeshActor, o['name'], o['position'], turn)
        a.set_actor_scale3d(unreal.Vector(o['scale'], o['scale'], o['scale']))
        c = a.static_mesh_component
        c.set_static_mesh(mesh)
        a.set_folder_path('Sky' if o['mesh'].startswith('sky') else 'Ground' if o['mesh'].startswith('ground') else 'Town')
        if not S['meshes'][o['mesh']]['shadows']:
            set_all(c, cast_shadow=False)
        if o['mesh'].startswith(('fir', 'bare', 'bush', 'grass', 'feather', 'reeds')):    # The hero walks through the twigs
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        if o['mesh'].startswith('sky'):    # Its light comes through the sky light
            set_all(c, cast_shadow=False, affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False)
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)

    sun = spawn(unreal.DirectionalLight, 'Sun', rotation=unreal.MathLibrary.make_rot_from_x(vector(S['sun']['way'])))
    sun.set_folder_path('Light')
    set_all(sun.light_component, mobility=unreal.ComponentMobility.MOVABLE, intensity=S['sun']['lux'], light_source_angle=1.2, atmosphere_sun_light=False,
            volumetric_scattering_intensity=1.5)
    sun.light_component.set_light_color(color(S['sun']['color']), False)
    sky = spawn(unreal.SkyLight, 'Sky light', S['stop'])
    sky.set_folder_path('Light')
    set_all(sky.light_component, mobility=unreal.ComponentMobility.MOVABLE, source_type=unreal.SkyLightSourceType.SLS_CAPTURED_SCENE, real_time_capture=False,
            sky_distance_threshold=200000.0, intensity=S['sky_light'], lower_hemisphere_is_black=False)
    for l in S['lights']:
        a = spawn(unreal.PointLight, l['name'], l['position'])
        a.set_folder_path('Light')
        c = a.point_light_component
        set_all(c, mobility=unreal.ComponentMobility.MOVABLE, intensity_units=unreal.LightUnits.CANDELAS, intensity=l['candela'], attenuation_radius=l['radius'],
                cast_shadows=l['shadows'], source_radius=8.0)
        c.set_light_color(color(l['color']), False)

    fog = spawn(unreal.ExponentialHeightFog, 'Fog', (S['stop'][0], S['stop'][1], 0))
    fog.set_folder_path('Light')
    set_all(fog.component, fog_density=.006, fog_height_falloff=.08, start_distance=2500.0, fog_cutoff_distance=250000.0, fog_max_opacity=.55,
            fog_inscattering_luminance=color((.44 * .5, .34 * .5, .62 * .5)), enable_volumetric_fog=True, volumetric_fog_distance=9000.0, volumetric_fog_extinction_scale=1.0)

    mood = spawn(unreal.PostProcessVolume, 'Mood')
    mood.set_folder_path('Light')
    mood.set_editor_property('unbound', True)
    looks = mood.get_editor_property('settings')

    def look(**values):
        for key, value in values.items():
            set_all(looks, **{f'override_{key}': True, key: value})
    # One nit of the scene is a white of 1.0, as in the O3DE game
    look(auto_exposure_method=unreal.AutoExposureMethod.AEM_HISTOGRAM, auto_exposure_min_brightness=-.26, auto_exposure_max_brightness=-.26, auto_exposure_bias=0.0,
         bloom_intensity=.5, vignette_intensity=.3, motion_blur_amount=0.0, film_grain_intensity=0.0,
         dynamic_global_illumination_method=unreal.DynamicGlobalIlluminationMethod.LUMEN, reflection_method=unreal.ReflectionMethod.LUMEN,
         lumen_scene_lighting_quality=2.0, lumen_scene_detail=2.0, lumen_final_gather_quality=2.0, lumen_reflection_quality=2.0,
         color_saturation=unreal.Vector4(1.08, 1.08, 1.08, 1.0), color_contrast=unreal.Vector4(1.05, 1.05, 1.05, 1.0))
    mood.set_editor_property('settings', looks)

    x, y, z = S['stop']
    spawn(unreal.PlayerStart, 'Start', (x, y + 180, z + 180), unreal.Rotator(yaw=-90))
    # Views for the pictures and the measurement: place from the stop and the point looked at, in meters (x east, y south, z up)
    for name, a, b in (('street', (22, 24, 2.0), (0, 0, 2.2)), ('close', (9, 13, 2.0), (-2, -3, 1.6)), ('side', (-14, 6, 2.0), (20, -20, 3.0)), ('trees', (20, -2, 1.8), (-8, -16, 4.0))):
        at = unreal.Vector(x + a[0] * 100, y + a[1] * 100, z + a[2] * 100)
        look_at = unreal.Vector(x + b[0] * 100, y + b[1] * 100, z + b[2] * 100)
        camera = spawn(unreal.CameraActor, f'View {name}', (at.x, at.y, at.z), unreal.MathLibrary.find_look_at_rotation(at, look_at))
        set_all(camera.camera_component, field_of_view=75.0, constrain_aspect_ratio=False)
        r = camera.get_actor_rotation()
        say(f'view {name}: BugItGo {at.x:.0f} {at.y:.0f} {at.z:.0f} {r.pitch:.1f} {r.yaw:.1f} 0')
    if not levels.save_current_level():
        problem('the level was not saved')
    say('objects', len(S['objects']), 'lights', len(S['lights']))


for step in STEPS:
    {'textures': make_textures, 'materials': make_materials, 'meshes': make_meshes, 'level': make_level}[step]()
unreal.log(f'STOP: BUILD {"OK" if not problems else "HAS PROBLEMS: " + str(len(problems))}')
for p in problems[:60]:
    unreal.log_warning('STOP PROBLEM: ' + p)
