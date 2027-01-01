"""Builds Niagara effects from scripts: see create_effects.py, which uses it.

Run it with scripts/create-effects.ps1. It calls the engine's NiagaraToolsets plugin, which is made for that but is experimental and off,
and is only turned on for the run. What that plugin has just edited is saved with an older compile of it, though it says all is compiled
(5.9.0): parts of an effect then play as their template. So a second run of the editor loads each effect, with fx.ForceCompileOnLoad on,
and saves it again (compile_systems).

An effect is a list of emitters, and an emitter's particles are HLSL expressions for what they start with and how they change, so that
all of it can be read in the script. In an expression: Particles.X, User.X (what C++ sets), Engine.DeltaTime, Engine.Owner.Position,
Particles.NormalizedAge, rand(x).
"""
import json
import time
import traceback

import unreal

TOOLSET = "NiagaraToolsets.NiagaraToolset_System"
TEMPLATE_SYSTEM = "/Niagara/DefaultAssets/Templates/Systems/RadialBurst.RadialBurst"
TEMPLATE_EMITTER = "/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal"
MODULES = "/Niagara/Modules/Emitter"
TYPES = {
    "float": "/Script/Niagara.NiagaraFloat",
    "vec2": "/Script/CoreUObject.Vector2f",
    "vec3": "/Script/CoreUObject.Vector3f",
    "position": "/Script/Niagara.NiagaraPosition",
    "color": "/Script/CoreUObject.LinearColor",
}
DEFAULTS = {"float": {"value": 0.0}, "vec3": {"x": 0.0, "y": 0.0, "z": 1.0}, "color": {"r": 1.0, "g": 1.0, "b": 1.0, "a": 1.0}}
# What the engine calls these; anything else an expression sets is a float unless its name ends in :type.
KNOWN = {"Particles.Position": "position", "Particles.Velocity": "vec3", "Particles.Color": "color", "Particles.SpriteSize": "vec2"}


def ref(path):
    return {"refPath": path}


def call(tool, **arguments):
    """Runs one of the toolset's tools, over as many frames as it takes."""
    result = unreal.ToolsetRegistry.execute_tool(TOOLSET, tool, json.dumps(arguments), None)
    while not result.is_complete:
        yield
    if result.error:
        raise RuntimeError(f"{tool}: {result.error}")
    return json.loads(result.value).get("returnValue") if result.value else None


def typed(name):
    """"Particles.Tint:color" is a color; without a type, what KNOWN says or a float."""
    name, _, kind = name.partition(":")
    return name, kind or KNOWN.get(name, "float")


def set_input(system, emitter, script, module, name, struct, value):
    yield from call("SetStackInputData", stackInputRef={"system": system, "emitterName": emitter, "scriptName": script, "moduleName": module, "inputNameStack": [name]},
                    inputData={"struct": ref(struct), "value": value})


def set_parameters(system, emitter, script, values):
    """One module that sets each of these to its expression."""
    parameters = []
    for name in values:
        name, kind = typed(name)
        parameters.append({"variable": {"name": name, "type": {"classStructOrEnum": ref(TYPES[kind]), "bIsStatic": False}}})
    module = yield from call("AddSetParametersModule", moduleLocationRef={"system": system, "emitterName": emitter, "scriptName": script}, parameters=parameters)
    for name, expression in values.items():
        yield from set_input(system, emitter, script, module["moduleName"], typed(name)[0], "/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression",
                             {"hlslExpression": " ".join(expression.split())})


def choose(system, emitter, module, name, enum, choice):
    yield from set_input(system, emitter, "EmitterUpdateScript", module, name, "/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum",
                         {"enum": ref(f"/Niagara/Enums/{enum}.{enum}"), "enumName": choice, "displayName": choice})


def add_emitter(system, name, material, spawn, update, burst=0, rate=0.0, renderer=None, properties=None):
    """burst: this many at once, and never again. rate: this many a second, for ever. update can be a list, for values that need the ones before."""
    yield from call("AddEmitter", system=system, templateEmitter=ref(TEMPLATE_EMITTER), emitterName=name)
    emitter = {"system": system, "emitterName": name}
    if properties:
        yield from call("SetEmitterData", emitterRef=emitter, emitterData={"propertyValues": json.dumps(properties)})
    module = "SpawnBurst_Instantaneous" if burst else "SpawnRate"
    added = yield from call("AddModule", moduleLocationRef={**emitter, "scriptName": "EmitterUpdateScript"}, moduleAsset=ref(f"{MODULES}/{module}.{module}"))
    # Left to the system, even one with a rate stops after a few seconds.
    yield from choose(system, name, "EmitterState", "Life Cycle Mode", "ENiagaraEmitterLifeCycleMode", "Self")
    yield from choose(system, name, "EmitterState", "Loop Behavior", "ENiagara_EmitterStateOptions", "Once" if burst else "Infinite")
    if burst:
        yield from set_input(system, name, "EmitterUpdateScript", added["moduleName"], "Spawn Count", "/Script/Niagara.NiagaraInt32", {"value": burst})
    else:
        yield from set_input(system, name, "EmitterUpdateScript", added["moduleName"], "SpawnRate", TYPES["float"], {"value": rate})
    for script, steps in (("ParticleSpawnScript", spawn), ("ParticleUpdateScript", update)):
        for step in steps if isinstance(steps, list) else [steps]:
            yield from set_parameters(system, name, script, step)
    yield from call("SetRendererData", rendererRef={**emitter, "rendererIndex": 0}, rendererData={"propertyValues": json.dumps({"Material": ref(material), **(renderer or {})})})


def compiled(system, name):
    """Waits for it, and says how it went."""
    for _ in range(6):
        for _ in range(20):
            yield
        state = yield from call("GetSystemCompileState", system=system)
        if not state["bIsCompiling"] and not state["bIsStale"]:
            return state
    raise RuntimeError(f"{name} doesn't finish compiling")


def create_system(folder, name, user, emitters):
    """emitters: what add_emitter takes, each as a dict. user: names C++ sets, with their types. Replaces what was in it."""
    path = f"{folder}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        system = ref(f"{path}.{name}")  # Emptied and filled again: the editor crashes when one is deleted that it has loaded.
    else:
        system = yield from call("CreateNiagaraSystem", assetName=name, assetPath=folder, templateSystem=ref(TEMPLATE_SYSTEM))
    summary = yield from call("GetSystemSummary", system=system)
    for old in summary["emitters"]:
        yield from call("RemoveEmitter", emitterRef={"system": system, "emitterName": old["emitterName"]})
    if user:
        yield from call("AddUserVariables", system=system, variablesToAdd=[
            {"name": f"User.{key}", "type": {"classStructOrEnum": ref(TYPES[kind]), "bIsStatic": False}, "defaultValue": {"struct": ref(TYPES[kind]), "value": DEFAULTS[kind]}}
            for key, kind in user.items()])
    for emitter in emitters:
        yield from add_emitter(system, **emitter)

    state = yield from compiled(system, name)
    issues = yield from call("GetStackIssues", system=system)
    problems = [f"{s.get('emitterName')} {s.get('scriptName')}: {e['message']}" for s in state["scripts"] for e in s["compileEvents"] if e["severity"] in ("Error", "Warning")]
    problems += [f"{i.get('shortDescription')}: {i.get('longDescription')}" for i in issues.get("issues", []) if i.get("severity") in ("Error", "Warning")]
    if state["bHasErrors"] or problems:
        raise RuntimeError(f"{name}: " + " | ".join(problems or [json.dumps(state)[:2000]]))
    if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {path}")
    unreal.log(f"EFFECT READY: {path}, {len(emitters)} emitters")


def check_lasting(path):
    """Runs it for half a minute: one that goes on for ever must still be going. The tests can't, as Niagara runs nothing without graphics."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    component = unreal.NiagaraFunctionLibrary.spawn_system_at_location(world, unreal.load_asset(path), unreal.Vector(), auto_destroy=False)
    component.set_force_solo(True)
    component.reinitialize_system()
    component.advance_simulation(600, 0.05)
    yield
    lasts = component.is_active()
    component.destroy_component(component)
    if not lasts:
        raise RuntimeError(f"{path} stops by itself")
    unreal.log(f"EFFECT LASTS: {path}")


def compile_systems(folder, lasting=()):
    """The second run: see above. lasting: the names of those that go on for ever."""
    if not unreal.SystemLibrary.get_console_variable_bool_value("fx.ForceCompileOnLoad"):
        raise RuntimeError("Run this with fx.ForceCompileOnLoad on")
    for _ in range(20):
        yield
    paths = [path.split(".")[0] for path in unreal.EditorAssetLibrary.list_assets(folder, recursive=False) if path.rsplit("/", 1)[1].startswith("NS_")]
    for path in paths:
        name = path.rsplit("/", 1)[1]
        system = unreal.load_asset(path)
        state = yield from compiled(ref(f"{path}.{name}"), name)
        if state["bHasErrors"]:
            raise RuntimeError(f"{name}: {json.dumps(state)[:2000]}")
        if not unreal.EditorAssetLibrary.save_loaded_asset(system, only_if_is_dirty=False):
            raise RuntimeError(f"Couldn't save {path}")
        unreal.log(f"EFFECT COMPILED: {path}")
        if name in lasting:
            yield from check_lasting(path)


def run(steps, seconds=240.0):
    """Runs a generator a step a frame, then closes the editor, also after an error or when it takes too long."""
    started = time.time()
    handle = None

    def finish(message):
        unreal.log(f"EFFECTS {message}")
        unreal.unregister_slate_post_tick_callback(handle)
        unreal.SystemLibrary.quit_editor()

    def tick(_):
        try:
            if time.time() - started > seconds:
                raise RuntimeError(f"Took over {seconds:.0f} s")
            next(steps)
        except StopIteration:
            finish("DONE")
        except Exception:
            unreal.log_error(f"EFFECTS {traceback.format_exc()}")
            finish("FAILED")

    handle = unreal.register_slate_post_tick_callback(tick)
