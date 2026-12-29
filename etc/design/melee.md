# Melee

A blow with whichever gun is in the hands, on **F**. It plays like Halo 3's; as with sweep sniping, only the feel is borrowed. Every number is config (`USweepSnipeSettings`, category *Melee*).

## Rules

- **70 damage**, shield first. Two blows kill a full player (70 shield, 45 health); one kills anyone without a shield. A body shot (60) and a blow kill too, in either order.
- **From behind it kills outright**, through any shield: when the blow goes within 60° of the way the victim faces.
- **It lunges.** With an opponent within 1.2 wu (3.7 m) of the eye and 12° of the aim, the attacker rushes at them until the blow lands, in the air too. Without one it's a swing on the spot, which still hits anyone within 0.5 wu (1.5 m) and 35° of the aim.
- **It lands 0.2 s after the key**, and the hands are busy for 0.9 s: no firing, zooming, reloading or throwing. It drops you out of the scope and **interrupts a reload**, whose rounds stay in reserve. Not while throwing a grenade, dead, or in a phase of the match where firing isn't allowed.
- **A blow that hits nobody knocks things on the ground about:** see [knocking.md](knocking.md).
- **Cover protects.** Nothing gets hit through a wall. Which part of the body is reached makes no difference, the head included.
- **Blows that cross both land.** If a blow kills someone whose own swing has begun and would reach the attacker, theirs lands in the same instant. Neither with a shield: both die and both score. If the attacker has one, they live.
- **A duel can't be won on a tie.** When both reach the winning score at once, play goes on until someone is ahead.
- A melee kill is named under the crosshair: *Knockdown*, or *Backstab* from behind.

The damage is Halo 3's (Halopedia's "strike", 70), and so are two blows to kill and both players dying and scoring. Halopedia gives no figures for reach, lunge, timing or the angle that counts as behind: those are initial values, to tune by play.

## How it works

- `Combat/MeleeMath` is the pure part: who is in reach, and what counts as behind.
- `UMeleeComponent` runs the attack. The swing and lunge start at once on the attacker's screen. The blow lands on a simulation tick: the client sends its view, and the server rewinds everyone, and the way they faced, to what the attacker saw, just as for a shot.
- **The blow follows whoever it was meant for.** If someone was in lunge range when the key went down, it's aimed at them, up to 60° off the view, so going past or over them at close range doesn't miss.
- `USweepSnipeMovementComponent` does the lunge as part of the predicted movement: one flag on the client's moves, with the direction in their acceleration. The server runs the same moves, so there's nothing to correct. It allows one lunge per attack, no longer than one takes, and only near someone.
- **Crossed blows** are judged on the server: a swing counts from when its request arrives, so it has the 0.2 s before the other's lands to get there.
- `Player/MeleeAnimation` keys the swing in code, for the attacker's view and for the body others see. Both hands stay on the rifle, and the head doesn't move, so it doesn't move the headshot target.

The sounds are made in monody, as the grenade's are: see [sticky-grenades.md](sticky-grenades.md). The swing swells until the blow lands, `MeleeHitSeconds` in.

## Bots

Bots melee anyone they see within lunge range, after `MeleeReactionSeconds` (by difficulty), and close in on someone within 6 m rather than back off.
