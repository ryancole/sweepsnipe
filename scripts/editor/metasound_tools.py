"""Builds MetaSounds from scripts: see create_footstep.py, which uses it.

It calls the engine's own builder (UMetaSoundBuilderSubsystem), which needs no extra plugin. A MetaSound is a graph of nodes; here each
is a call that returns its output, so that a sound reads like arithmetic and all of it is in the script:

    sound = MetaSound("MS_Hum")
    sound.finish(sound.times(sound.node(SINE, Frequency=100.0), 0.5), done)

To see a node's inputs, in the editor's Python: unreal.get_editor_subsystem(unreal.MetaSoundEditorSubsystem).describe_node_class(...).
"""
import unreal

ADD = ("UE", "Add", "Audio")
MULTIPLY = ("UE", "Multiply", "Audio")
SCALE = ("UE", "Multiply", "Audio by Float")
SINE = ("UE", "Sine", "Audio")
NOISE = ("UE", "Noise", "Audio")
FILTER = ("UE", "Biquad Filter", "Audio", 2)  # Its version, where that isn't 1.
SHAPER = ("UE", "WaveShaper", "Audio")
ENVELOPE = ("AD Envelope", "AD Envelope", "Audio")
RANDOM = ("UE", "RandomFloat", "")
RANDOM_TIME = ("UE", "RandomTime", "")

BAND_PASS = 2  # Of the filter's types.
TANH = 2  # Of the shaper's.
WHITE = 1  # Of the noise's. It makes pink unless told.


def checked(result, what):
    """The builder returns what it made, then whether that went well."""
    *made, outcome = result if isinstance(result, tuple) else (result,)
    if outcome != unreal.MetaSoundBuilderResult.SUCCEEDED:
        raise RuntimeError(f"MetaSound: {what} failed")
    return made[0] if len(made) == 1 else made


class Output:
    def __init__(self, node, name):
        self.node, self.name = node, name


class MetaSound:
    """A mono sound that plays once."""

    def __init__(self, name):
        self.name = name
        self.literals = unreal.get_engine_subsystem(unreal.MetaSoundBuilderSubsystem)
        self.builder, self.on_play, self.on_finished, self.audio = checked(
            self.literals.create_source_builder(name, unreal.MetaSoundOutputAudioFormat.MONO, True), name)

    def node(self, kind, out=None, **inputs):
        """Adds a node. Inputs are numbers or other nodes' outputs, with _ for a space in a name. out: which output to return."""
        added = checked(self.builder.add_node_by_class_name(unreal.MetasoundFrontendClassName(*kind[:3]), *kind[3:]), f"adding {kind}")
        for name, value in inputs.items():
            self.set(added, name.replace("_", " "), value)
        if out is None:
            out = {ENVELOPE: "Out Envelope", RANDOM: "Value", RANDOM_TIME: "Value", SINE: "Audio", NOISE: "Audio"}.get(kind, "Out")
        return Output(added, out)

    def set(self, node, name, value):
        pin = checked(self.builder.find_node_input_by_name(node, name), f"finding {name}")
        if isinstance(value, Output):
            source = checked(self.builder.find_node_output_by_name(value.node, value.name), f"finding {value.name}")
            checked(self.builder.connect_nodes(source, pin), f"connecting {value.name} to {name}")
        elif isinstance(value, unreal.MetaSoundBuilderNodeOutputHandle):
            checked(self.builder.connect_nodes(value, pin), f"connecting to {name}")
        else:
            make = self.literals.create_int_meta_sound_literal if isinstance(value, int) else self.literals.create_float_meta_sound_literal
            checked(self.builder.set_node_input_default(pin, make(value)[0]), f"setting {name}")

    def plus(self, first, *others):
        for other in others:
            first = self.node(ADD, PrimaryOperand=first, AdditionalOperands=other)
        return first

    def times(self, sound, other):
        """other: a sound, or a number or an output that is one."""
        level = not isinstance(other, Output) or other.name == "Value"
        return self.node(SCALE if level else MULTIPLY, PrimaryOperand=sound, AdditionalOperands=other)

    def between(self, low, high):
        """Another number each time the sound plays."""
        return self.node(RANDOM, Min=low, Max=high)

    def save(self, package, audio, done, like):
        """audio: what's heard. done: the output that says it's over. like: a wave whose attenuation, class and so on it takes."""
        source = checked(self.builder.find_node_output_by_name(audio.node, audio.name), "finding the sound")
        checked(self.builder.connect_nodes(source, self.audio[0]), "connecting the sound")
        source = checked(self.builder.find_node_output_by_name(done.node, done.name), "finding the end")
        checked(self.builder.connect_nodes(source, self.on_finished), "connecting the end")
        path = f"{package}/{self.name}"
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            raise RuntimeError(f"{path} exists, and the engine can't build over it, nor delete one it has loaded. Use scripts/create-metasounds.ps1")
        checked(unreal.get_editor_subsystem(unreal.MetaSoundEditorSubsystem).build_to_asset(self.builder, "Sweep Snipe", self.name, package, like), "building the asset")
        asset = unreal.load_asset(path)
        if not asset or not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
            raise RuntimeError(f"Couldn't save {path}")
        return asset
