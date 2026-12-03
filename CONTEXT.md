# Domain context

This file defines the terms that this project uses. It does not tell how the
code works. Read [`docs/architecture.md`](docs/architecture.md) for that.

## Destination

The state in which this project is complete. The roadmap issue
([#1](https://github.com/gibranfelix/oot-vr/issues/1)) contains it. The project
got to the destination on 2026-10-02. The destination is not a task list and not a date.
It describes what success is.

## Standalone

The game runs natively on the headset, without a PC. Other VR ports of Ocarina
of Time need a PC.

## PCVR

The game runs on a PC. The headset is a display that connects with a cable or
with Air Link.

## Practical floor

The quality level of the destination. The player must be able to get to the end
of the game. Crashes are acceptable when the player can save frequently, load
again, and go around the problem. A "no crashes" level is not possible to
measure in a game of 25 to 30 hours.

## Main line

The scope of the destination: the Deku Tree, Dodongo's Cavern, Jabu-Jabu's
Belly, the five adult temples, and Ganon. Optional content is not part of the
destination: Gold Skulltulas, masks, and precision minigames. If a minigame does
not work in VR, the project did not fail.

## VR comfort

The player must not feel sick. VR comfort is part of the destination. The
target is sessions of one hour without discomfort.

## Item kinds

How the player uses an item in VR first person.

| Kind | Items | Use |
|---|---|---|
| Melee weapon | Swords, Deku stick, Megaton Hammer | Swing the hand. |
| Aimed weapon | Bow, slingshot, hookshot, longshot | The shot goes along the weapon model. |
| Throwable item | Boomerang, bombs, bombchus, Deku nuts | Throw with the arm. The off-hand trigger is a second way. |
| Instant item | Bottles with contents, ocarinas, spells, Lens of Truth, masks, magic beans, trade items | The item selector uses the item immediately. |

The empty bottle comes to the hand. The off-hand trigger swings it.

## Item selector

The VR menu that puts an item in the hand, or a bomb, a bombchu, or a Deku nut on
the belt. The player selects an item with the hand or with the right thumbstick.
The item selector does not use a throwable item.

## Belt

The place at the front of Link's waist where a bomb, a bombchu, or a Deku nut
waits. The item selector puts the item on the belt. The player takes it from the
belt with either hand. The fuse of a bomb or a bombchu starts when the item
leaves the belt. A bombchu does not fly: it starts on the floor below the hand.

## String pull

The sword hand holds the string of the bow or the slingshot with the grip, and
pulls it back. The release of the grip shoots.

## Carry

The hands lift and throw objects. One grip lifts a small object: a pot, a rock,
a bush, a crate, a bomb flower, a bomb, or a cucco. Two grips lift the silver
boulder and hold a block. Only the A button lifts the golden gauntlet pillar.

## Aim mark

A point on the surface where a shot will hit. It shows while the player aims.

## Charge pose

The pose of Link before a spin attack. The sword hand is below the chest, at
the side of the hip. The tip of the blade points back. The charge pose starts
the charge. Then the player can move the charged sword freely.

## Spin attack

A sword attack that hits all around Link. In VR first person, the player puts
the sword in the charge pose, then swings the sword. This swing is the release
swing. The view does not turn.

## Magic spin

A spin attack that uses magic. Link must have magic. A full charge hits a
larger area.

## Port assets and game assets

Two different sets of files. They go to the headset in different ways.

- `soh.o2r` contains the **port** assets. The build makes this file, and the
  APK contains it.
- `oot.o2r` contains the **game** assets. The player makes this file from a dump
  of a cartridge or disc that the player owns. The player must own a legal copy
  of the game.

This repository never contains game assets.

## Mod

An `.o2r` or `.otr` file that changes textures, models, or texts. Its author
gives it. This project does not give mods.

## Mod list

The mods that the game downloads from the page of their author. Any person can
request to add or remove a mod in an issue.

## Player folder

`oot-vr/` on the headset. It contains the mods, the saves, the config, and
optionally `oot.o2r`. The player opens it with a file manager on a PC.

## Pre-rendered room

A room that the N64 shows as a fixed 2D image, for example the house of Link.
Without a mod, these rooms show flat colors in VR.

## Release

An APK that the project publishes on GitHub with a version tag, for example
`v0.6.0-beta`. The project marks each new release as the latest release.

## Update

The game finds a newer release, downloads its APK, and installs it on the
headset. The player starts the update from the VR menu. The saves stay.

## Quest type

The way to play that the player selects in the file select. The quest types
are Normal, Master Quest, Boss Rush, EXPLORE, and ARENA.

## Boss Rush

A quest type with only the boss fights. The game does not save a Boss Rush
file. When Link dies, the game goes back to the file select.

## EXPLORE

A quest type that starts a saved file as adult Link with all the equipment.
It has no end.

## ARENA

A quest type with waves of enemies in one closed scene. The player selects the
scene in the quest menu: Phantom Ganon, Ganon, or Coliseum. Like Boss Rush,
the game does not save an ARENA file. When Link dies, the game goes back to the
file select.

## Elite wave

Each fifth wave of ARENA. All its enemies are Hyper. From wave 10 it has named
enemies of level 4: Dark Link and the Iron Knuckles. Each elite wave from
wave 25 has one more enemy of level 4. An elite wave gives 3 times the wave
bonus.

## Ambush

A wave where the enemies come from all the gates at the same time. Elite waves
and all the waves from wave 35 are ambushes.

## Sky phase

The light of the Coliseum in a wave: sunset, dusk, night, or blood moon. The
hardest enemy level of the wave selects it.

## Run

One ARENA game, from the start to the death of Link. Rupees and items do not
go to the next run.

## Wave

A group of enemies that the game spawns at one time in ARENA. The next wave
starts when all the enemies of the wave are dead.

## Shop

The stop after each ARENA wave. Business Scrubs sell healing, ammo, and gear
for rupees. A scrub starts the next wave.

## Hyper enemy

An enemy that moves and attacks two times faster. The Hyper Enemies setting of
Ship of Harkinian makes all enemies Hyper. In ARENA, the wave selects the Hyper
enemies.
