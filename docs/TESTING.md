# Far Worlds: how it was tested

Contains spoilers. All of this was done with Endless Sky 0.11.4. The plugin was also loaded with the development version of
the game (0.11.5-dev, commit `a7adf423`).

## 1. Automatic playthroughs

`tests/storybot.cpp` is a small program that is linked against the game itself and plays the story without drawing it. It uses
the game's own code for missions, conversations, events, the map, dates, reputation and saving. It starts a new pilot, reads
every conversation, picks an answer, travels to the next destination, and goes on until 420 days after the homecoming. At
random moments it saves, loads the save and compares the two.

What it picks is up to a *persona*, a short list of preferences in `tests/personas.txt`:

| Kind | Personas |
|---|---|
| One alignment each, played through | shepherd (waking, harmony), auditor (harmony by a lie), rebel and zealot (silence), tyrant (dominion), mercenary (the good piece), trickster (flip the board), coward (walk away), nurse |
| Bad behavior | loses every fight, turns everything down, changes their mind, sells Ysa, keeps the black stone |
| At random | anything at all; anything at all, but for one ending each (seven of these) |
| Bad manners | aborts missions now and then, aborts them all the time, ignores nearly everything, wanders off |
| Keeps away | never meets Quill, never meets Achterberg, meets nobody before the war, still has Pell on board when Ysa is taken (two of these) |

The bot was built with the address and undefined-behavior sanitizers, and warnings from the game are written down (with one exception, see below).

**The last full run, on the released version:** 34 personas, five runs each. All 170 runs got home, and each of them had
exactly one ending.

| Ending | Runs |
|---|---|
| Dominion | 35 |
| Flip the board | 30 |
| Harmony | 24 |
| The good piece | 24 |
| Silence | 23 |
| Walk away | 23 |
| Waking | 11 |

- No warnings from the sanitizers, and one kind from the game: "Cannot reach target system", now and then, for a mission ship that is
  on its way to or from Deneb. The game loads such ships before it restores the hyperspace links that events have added, so it lets
  them choose their route again. The same can happen to any pilot who has finished the main campaign. `tests/run.sh` does not
  print these.
- About 2,400 times the game was saved and loaded again in the middle of the story, and the pilot was the same afterwards. The
  one exception is meant to happen: a mission that is about to fail does so while the save is being loaded.
- 99.2% of the 1,678 paragraphs, choices and dialogs were seen at least once. Together with the runs just before it, everything was
  seen but five lines: what you are told when you abort the mission "A Borrowed Voice", two reminders that an escort is still on
  its way, and two variants for players who sell the black stone or put off fetching Pell at an unusual moment. Those five were
  only read.
- A playthrough takes between 83 and 201 landings, and typically 115.

Before that, on earlier versions of the text, there were about 640 more playthroughs. They are where most of the
fixes below came from.

One more variant starts from an ordinary pilot who has just finished the main campaign, instead of from the start scenario. The
first letter arrives five to eight weeks later, and the story runs to its end from there (6 of 6 runs).

### What it found

All of these are fixed.

- The door did not open in time, because an event without a number means "tomorrow".
- The first mission of an ending was not offered after the conversation in which you choose it.
- The Dominion choice could run on into the Good Piece, and end the story twice. (`tests/check.py` now looks for the cause.)
- Missions that you had aborted could not be picked up again, and in the prologue that ended the story.
- Three threads never told you to go back to the person who had sent you.
- After Dominion, Whim could not be landed on, and so its last scene could not be seen.
- Pell, a passenger, could still be delivered to a prison that you were about to break into.
- One job was offered on a planet that has no job board.

## 2. In the real game

These were played by the game itself, with its own autopilot and combat, through the test scripts that Endless Sky supports:

| What | 0.11.4 | Development version |
|---|---|---|
| Pugglemug, through the door, the Parlor, out at Selvage, land, next mission | passed | passed |
| Evensong: the large battle, with allies, until the mission completes on Vesper | passed | passed |
| The way home: Selvage, through the door, Deneb, Pugglemug, the homecoming | passed | passed |

The start screen, the new pilot conversation, the first letter, planets, the map, the shipyard, hails and the wormhole were also
looked at in screenshots.

## 3. Reading

- The game's own parser (`--parse-assets`) reports no errors on either version.
- `tests/check.py`: no unknown missions, events or conversations; no name that the base game uses already (both versions); no
  unbalanced quotes; no paragraph that runs on into the wrong branch.
- No condition is read that is never set.
- The complete text was read once more from start to finish by a second reader, who had not written it, looking only for
  contradictions. That produced dozens of corrections: scenes with Ysa in them while she was a prisoner, people who knew
  things that they had never been told, a coin that was flipped after it had been given away. (The "second reader" was an AI,
  as was the first.)

## What was not tested

- **No human being has played it from beginning to end.** Whether the pacing is right, and whether the twist lands, only a
  player can say.
- The bot decides fights with dice, and its escorts never fall behind. Apart from the large battle, the difficulty of the fights
  was judged by comparing the strength of the ships on both sides, not by flying them.
- Pilots with unusual saves: other plugins that change Deneb, or campaigns other than the Free Worlds one.
- Versions before 0.11.4.
- Only Linux was used. There is nothing in the plugin that depends on the system.

## Running it yourself

```
tests/check.py    <endless-sky folder>                                  # a few seconds; needs only the game's data
tests/build.sh    <endless-sky 0.11.4 source folder> <work folder>      # builds the game and the bot
tests/run.sh      <endless-sky folder> <work folder> 0 5                # every persona, five times: about fifteen minutes
tests/coverage.py <work folder>/out                                     # which lines nobody has seen
```

`START=default tests/run.sh ...` begins with a pilot who has finished the main campaign.
