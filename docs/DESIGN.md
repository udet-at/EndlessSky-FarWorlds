# Far Worlds: design notes

**This file spoils everything.** Read it if you want to change the plugin, or after you have finished it.

## The idea

*Manipulation versus agency.* The Pug spend three letters teaching the player that they can be predicted. The player then
arrives in a place where that has already been done to a whole civilization, with the player's own voice.

| What the player believes | What is true |
|---|---|
| The letters come from the future. | They are the "perfect prediction" scam: 1,024 captains, half told yes, half told no, the losers discarded, ten rounds. |
| The scam was the whole trick. | The ten questions were a training set. The Pug needed something that could write in the player's hand, so they built a copy of the player out of the answers. |
| The Voice that rules the Far Worlds happens to sound like them. | It *is* that copy. The door's far mouth is 212 years in the past. It thinks that it is the player. |
| The Voice foresees the future. | It knows people well enough that they stopped surprising it, and then stopped surprising themselves. It runs on 90,000 sleeping Ithri. |
| The Archivist of Colophon is a nice old man. | He is Froid Kim Noor, the last of the nine Pug who planted the Far Worlds. He told the Voice that the other eight meant to clear the board. |
| The Voice's wish to go home is touching. | It is touching. It is also the design: a stone that wants to be carried back through the door. |
| Act three's sealed letters are more tricks. | They are the calibration. If the player and the Voice still agree after everything, the model is not a portrait but a law, and can be made of anybody. |

The act three predictions are **real**. Each one is computed from the player's tallies *before* the choice is offered, and the
player can beat it. "Opened early" is predicted too, but only as a joke.

## Structure

```
Prologue            Letter One -> Letter Two (Tobias Wren) -> The third letter -> Through the Door (the Parlor)
Act one             First Light -> A Borrowed Voice -> three leads
Act two             Concordance:  A Dull Convoy -> The Unforeseen (Pell) -> [Somewhere Unwritten] -> Grace Note
(any two threads,   Unread:       Noise -> Tenor Yards -> Two Heads -> The Sleepers
 in any order)      Exchange:     Be Seen -> The Other Captain -> The Patient Buyer
                    Ithri:        Undersong -> Nine Cups -> Cradle
                    Finch:        A Cup Gone Cold
                    The Summons -> The Audience
Act three           Taken (letter 1) -> Evensong (letter 2) -> The Ninth Place (letter 3, and the choice of an ending)
Endings             Walk Away | Harmony | Silence | Waking | Dominion | The Good Piece | Flip the Board
Epilogue            Homecoming -> An Ocean / Rain on a Window -> Postscript -> Second Post; "Afterward" scenes in the Far Worlds
```

`Far Worlds: The Way Back` is the one objective that is active throughout. If it is ever lost, the next landing restores it.

**Nothing in the main line can be lost for good.**

- A thread that fails still counts (`far: threads` goes up on failure). If the player finishes fewer than two of them, the
  Voice sends for them anyway after 240 days.
- The war at the start of act three closes any side thread that is still open.
- Every main mission can be aborted and picked up again where it was given. For the ones in act two the test is
  `"X: offered" == "X: aborted"`: it is true until the player has said yes or no, and true again after each abort.
- `Through the Door, Again` catches a player who aborts the mission and then flies through the door all the same.
- Threads that lead back to where they began have small pointer missions (`Word from Achterberg`, `Word from Quill`,
  `Tell the Dreamers`), so that nobody has to guess.
- While Ysa is a prisoner (`Far Worlds: Taken` is active), no scene that she is in can be offered or completed.

**Offering the next mission on the same landing.** The game decides which missions to create *before* it plays the conversation
of the one that has just been completed, and asks again before it offers them. That is why the first mission of each ending has a
condition of the form `or { has "far: path X" ; and { has "The Ninth Place: done" ; not "far: finale" } }`.

## Who the Voice became

The second letter asks the player to deal with a dying man named Tobias Wren. What they do is the *last thing the copy
remembers*, and so it decides what sort of god it became. This changes greetings, the Quiet House, Wren's Day, the barns on
Tillage and the audience itself.

| Choice | Flag | The Voice became | The Quiet House is |
|---|---|---|---|
| Sat with him | `far: echo shepherd` | A Shepherd. Nobody may be alone. | A ward where nobody is ever left alone |
| Wrote down what he owned | `far: echo auditor` | An Auditor. Nobody may be lost. | A registry looking for the error |
| Played cards | `far: echo gambler` | A Gambler. Everybody is told the odds. | A lottery |

## Conditions

All story conditions start with `far: `. Mission names start with `Far Worlds: ` and jobs with `Far Jobs: `.

**Tallies:** `mercy`, `ledger`, `order`, `liberty`, `ambition` (alignment); `obeys`, `defies`, `doubts` (how the player reacts to
being predicted); `static` (how much the player has disturbed the Far Worlds); `clues`, `threads`, `calibration`, `surprises`;
`ysa trust`, `finch trust`, `quill trust`, `voice trust`.

**The sealed letters** use `far: predicted` and `far: decided`:

| Letter | 1 | 2 | 3 | Predicted from |
|---|---|---|---|---|
| Roake | forgive | lock the door | shoot | mercy / ledger / ambition |
| Evensong | hold the line | break it | save the white ships | order / liberty / mercy |
| The key | take it | push it back | (drink his tea) | obeys / defies |

Letting Ysa decide about Roake (4) and drinking Finch's tea (3) are never predicted. A match raises `calibration`; a miss raises
`surprises`.

**Large, visible decisions and what they change**

| Decision | Flags | Where it shows |
|---|---|---|
| One sack of grain | `famine`, `fed lantern`, `sey favor` | Prices, traffic, Lantern, Contango, news, the Voice, Finch's notebook |
| Pell | `pell delivered`, `free`, `released`, `refused` | The Quiet House, letters, a second chance to go back for her |
| The High Cantor | `dahl exposed`, `protected`, `owned`, `broadcast` | Who reads the Readings; patrols; who helps at Matins |
| The bomb at the Yards | `yards bombed`, `emptied`, `betrayed`, `refused` | The station, the shipyard's stock, patrol strength |
| Quill's coin | `coin secret`, `exposed`, `owned`, `thrown` | Who leads the Unread, the raid, Whim afterward |
| The raid on the ice | `ithri massacre`, `raid called off`, `raid stop` | Closes or opens the Waking; the Voice goes blind |
| Ansel Roake | `roake bought`, `broken out`, `left`; `ysa betrayed`; then `spared`, `abandoned`, `dead` | Hunters; Selvage Light; the homecoming |
| Evensong | `vesper held`, `burned`, `saved` | Vesper's government, port and traffic; news |

**Endings**

| Ending | Needs | Variations |
|---|---|---|
| Walk Away | Take the key | - |
| Harmony | - | `harmony reformed` / `harmony absolute`; Finch leaves, stays or is killed |
| Silence | - | The Voice says goodbye, goes quietly, or chooses it; Finch passes, answers or is shot |
| Waking | `solved`, `cradle`, no `ithri massacre` | The Voice comes home with you, or stays |
| Dominion | - | Kind or hard; four ways past Ysa |
| The Good Piece | - | Lie to the Voice, or tell it the price |
| Flip the Board | `calibration` <= 1 or `voice trust` >= 4, and Finch not warned by the stone (or an ally) | Kind, cruel or silly letters; Finch is fooled, understands, or helps |

## Files

`data/far worlds/`

- `far map.txt`, `far planets.txt`, `far governments.txt`, `far sales.txt` - the galaxy
- `far ships.txt`, `far outfits.txt` - equipment
- `far events.txt` - every change to the map; nothing in it has a fixed date
- `far substitutions.txt` - greetings that depend on the Voice's temperament
- `far start.txt` - the start scenario
- `far 0` to `far 5` - the story, in order
- `far side stories.txt`, `far jobs.txt`, `far news.txt`

## House rules for the text

- Second person, present tense, dry. The horror is always polite.
- The Voice pauses before the important noun and breathes in odd places. Forgeries get the breathing wrong.
- Pug smell of wet chalk. Pug legs are longer than ours. Pug believe that tea would kill them; none of them has ever checked.
- Severin Dahl is "they". Mek Wor Noor and the older Pug are "it". Froid Kim Noor is "he", because he chose to be.
- ASCII only, with " - " for a dash.
- When two paragraphs are alternatives (each with its own `to display`), and the last of them ends in a `goto`, `accept` or
  `decline`, then *both* need it. The game skips the `goto` of a hidden paragraph. `tests/check.py` looks for this.
- Quill is fifty. The coin is thirty-one years old, as far as she is concerned.
- Nobody in the Far Worlds is stupid, and nobody is only wrong. If a choice has an obviously right answer, rewrite it.
