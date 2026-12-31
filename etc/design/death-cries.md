# Death cries

Whoever dies cries out: a short grunt or cry when killed, a long scream when they fell off the map. Everyone near enough hears it, from the body.

## How it works

- `ACorpse::Spawn` plays it (`ShotAudio::PlayDeathCry`), attached to the ragdoll, so a scream goes down with whoever falls. Like the corpse it's cosmetic: each client plays its own, players may hear different ones, and the dedicated server has none. Range dummies cry too.
- The sounds are `DeathCrySounds` and `FallScreamSounds` in `USweepSnipeSettings`, played one after another. They carry as far as other hits do (`SA_Impact`, 60 m) and are as loud as the body hit's placeholder.

## Making them

1. `scripts/audio/make_death_voices.py` has Qwen3-TTS make cries in invented voices, from descriptions. It needs the voice design server: see [announcer.md](announcer.md#generating-a-voice). Many takes come out as speech or far too long, so pick by ear.
2. The best are finished in monody (`etc/audio/DeathCries.monody.json`): a tone or a semitone deeper, more chest, some strain, dulled above 9 kHz as if from inside a helmet, and a touch of room.
3. `scripts/audio/cut_death_cries.py` cuts monody's render into `src/SweepSnipe/Saved/EffectMonody`.
4. `scripts/editor/import_effects.py S_DeathCry1 ...` imports them.

**Original only.** Other games' cries may be listened to for their length and feel. Never use, process or clone a recording of one.
