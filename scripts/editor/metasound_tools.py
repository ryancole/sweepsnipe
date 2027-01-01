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
PLAYER = ("UE", "Wave Player", "Mono")
STEREO_PLAYER = ("UE", "Wave Player", "Stereo")
PICK = ("Array", "Random Get", "WaveAsset:Array")
RANDOM = ("UE", "RandomFloat", "")
RANDOM_TIME = ("UE", "RandomTime", "")

LOW_PASS, HIGH_PASS, BAND_PASS = 0, 1, 2  # Of the filter's types.
TANH, HARD_CLIP = 2, 4  # Of the shaper's.
SAME_DATA = 2  # Of how picks share what they picked last: the other ways don't work for a sound that was made ready in advance.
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
    """A sound that plays once, in mono or stereo."""

    def __init__(self, name, stereo=False):
        self.name = name
        self.literals = unreal.get_engine_subsystem(unreal.MetaSoundBuilderSubsystem)
        self.builder, self.on_play, self.on_finished, self.audio = checked(
            self.literals.create_source_builder(name, unreal.MetaSoundOutputAudioFormat.STEREO if stereo else unreal.MetaSoundOutputAudioFormat.MONO, True), name)

    def node(self, kind, out=None, **inputs):
        """Adds a node. Inputs are numbers or other nodes' outputs, with _ for a space in a name. out: which output to return."""
        added = checked(self.builder.add_node_by_class_name(unreal.MetasoundFrontendClassName(*kind[:3]), *kind[3:]), f"adding {kind}")
        for name, value in inputs.items():
            self.set(added, name.replace("_", " "), value)
        if out is None:
            out = {ENVELOPE: "Out Envelope", RANDOM: "Value", RANDOM_TIME: "Value", PICK: "Value", PLAYER: "Out Mono", SINE: "Audio", NOISE: "Audio"}.get(kind, "Out")
        return Output(added, out)

    def set(self, node, name, value):
        pin = checked(self.builder.find_node_input_by_name(node, name), f"finding {name}")
        if isinstance(value, Output):
            source = checked(self.builder.find_node_output_by_name(value.node, value.name), f"finding {value.name}")
            checked(self.builder.connect_nodes(source, pin), f"connecting {value.name} to {name}")
        elif isinstance(value, unreal.MetaSoundBuilderNodeOutputHandle):
            checked(self.builder.connect_nodes(value, pin), f"connecting to {name}")
        else:
            checked(self.builder.set_node_input_default(pin, self.literal(value)), f"setting {name}")

    def literal(self, value):
        if isinstance(value, list):
            return self.literals.create_object_array_meta_sound_literal(value)
        if isinstance(value, unreal.Object):
            return self.literals.create_object_meta_sound_literal(value)
        if isinstance(value, bool):
            return self.literals.create_bool_meta_sound_literal(value)[0]
        return (self.literals.create_int_meta_sound_literal if isinstance(value, int) else self.literals.create_float_meta_sound_literal)(value)[0]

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

    def recorded(self, paths, pitch, stereo=False):
        """One of these recordings, never the same twice in a row, up to this many semitones higher or lower. Returns what's heard on
        each side, and its end."""
        waves = [unreal.load_asset(path) for path in paths]
        play, wave = self.on_play, waves[0]
        if len(waves) > 1:
            # In development builds the engine warns that it can't find a "Graph Hierarchy": this way of sharing doesn't need it.
            wave = self.node(PICK, Next=self.on_play, In_Array=waves, No_Repeats=1, Enable_Shared_State=True, Shared_State_Behavior=SAME_DATA)
            play = Output(wave.node, "On Next")
        player = self.node(STEREO_PLAYER if stereo else PLAYER, Play=play, Wave_Asset=wave, Pitch_Shift=self.between(-pitch, pitch))
        return [Output(player.node, name) for name in (("Out Left", "Out Right") if stereo else ("Out Mono",))], Output(player.node, "On Finished")

    def tilted(self, sides, low_hz, low, high_hz, high):
        """More or less of the lows and the highs each time: between these parts of them added, or taken away. The same on every side."""
        lows, highs = self.between(*low), self.between(*high)
        return [self.plus(side, self.times(self.node(FILTER, In=side, Cutoff_Frequency=low_hz, Type=LOW_PASS), lows),
                          self.times(self.node(FILTER, In=side, Cutoff_Frequency=high_hz, Type=HIGH_PASS), highs)) for side in sides]

    def fade(self, attack, shortest, longest, trigger=None):
        """1 at its loudest, then falling away as exp(-t / decay), with a decay between these, in seconds. Returns the fade, and its end."""
        # A straight line to the fourth power is close to that, and really ends.
        line = self.node(ENVELOPE, Trigger=trigger or self.on_play, Attack_Time=attack, Decay_Time=self.node(RANDOM_TIME, Min=4.0 * shortest, Max=4.0 * longest))
        square = self.times(line, line)
        return self.times(square, square), Output(line.node, "On Done")

    def capped(self, sound, ceiling=0.95):
        """Never past this. Only for peaks of a few samples, as it cuts them off."""
        return self.node(SHAPER, In=self.times(sound, 1.0 / ceiling), Amount=1.0, OutputGain=ceiling, Type=HARD_CLIP)

    def save(self, package, audio, done, like):
        """audio: what's heard, or a list of both sides. done: the output that says it's over. like: a wave whose attenuation, class and so on it takes."""
        for side, pin in zip(audio if isinstance(audio, list) else [audio], self.audio, strict=True):
            source = checked(self.builder.find_node_output_by_name(side.node, side.name), "finding the sound")
            checked(self.builder.connect_nodes(source, pin), "connecting the sound")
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
