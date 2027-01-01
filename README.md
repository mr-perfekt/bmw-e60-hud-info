# bmw-e60-hud-info

Title and artist of a new track on the factory head-up display of an
E60-generation BMW with the CIC head unit, for a few seconds, with the picture
BMW put into the display for it and never used.

![MP3, Night Road, Emulated Band, above the speed](docs/title.png)

The picture comes from an
[emulator](https://github.com/mr-perfekt/bmw-e60-hud-emulator) that runs the
display's own firmware; the track is made up.

The music can come from:

- the CIC's hard disk, also what was imported to it from a stick: the CIC's own
  USB port only imports, it does not play;
- the Combox: a phone on Bluetooth, or its USB port with a stick or an iPhone;
- CarPlay, if the [CarPlay plugin](https://github.com/wdijahah/bmw-cic-mmi) is
  installed (2026.12.16 or newer). It is not needed: without it the other
  sources work all the same, and nothing of it is part of this plugin.

It can also let the display show **an incoming call**: the receiver and the
caller's name, or the number. BMW put that into the display, too, and then left
its box out of the menu. The display listens to telephone number 0 on the car's
MOST ring only, and a Combox answers as number 1, 2 or 3, so this plugin passes
the calls on.

This is a plugin for HmiMain, the CIC's user interface. It adds the boxes
"Entertainment" and "Incoming call" to the display's menu, with the names BMW
gave them.

Use it at your own risk, and only if you can bring a CIC back on your own: keep
the flash backup the stick makes, and have a way to write it back.

## What the car needs

- An E60, E61, E63 or E64 with the factory head-up display.
- A CIC with the HmiMain build `B1107-501-1121A`. On any other build the plugin
  does nothing.
- The coding below.

## Coding

| Unit | Parameter | Value | What for |
|---|---|---|---|
| CIC | `REMOTE_HMI` | `aktiv` | Without it the CIC loads no plugins at all. |
| Head-up display | `ENTERTAINMENT_AUSSTATTUNG` | `aktiv` | Without it the display shows no music. |
| Head-up display | `TELEFON_AUSSTATTUNG` | `aktiv` | Without it the display shows no calls. |

With NCS Expert: read the unit's coding, set the value, code the unit. Keep them
in your manual changes (FSW/PSW): coding the unit again later puts them back to
their defaults otherwise.

The install stick only reads `REMOTE_HMI` and writes it to `INFLOG.TXT`; it
changes no coding.

## Use

Settings > Head-up display > Info displayed:

- **Entertainment** switches the titles. The display keeps the choice, one for
  each key.
- **Incoming call** switches the calls, in the same way.
- **M View has to be off**, it takes the place of both. Navigation need not be
  ticked.

A new track shows for 4 seconds; then the display itself brings back what was
there. A line has room for 18 characters and is cut between two words.

A call shows for 5 seconds while it rings, and goes at once when it is answered
or over. It takes the place of the arrows and of the sign for that time.

## Limits

- No titles while BMW's route guidance is on: its arrows have the same place.
- The display's picture always says "MP3", whatever the source is.
- No radio stations.
- Calls only from the phone that is connected to the CIC over Bluetooth, not from
  a second one beside it. A call in CarPlay does not pass there and is not shown.
- A call shows up to a second after the phone begins to ring.

## Beside other plugins

It draws nothing itself, so it gets along with a plugin that does, such as
[bmw-e60-hud-sli](https://github.com/mr-perfekt/bmw-e60-hud-sli) (1.1 or
newer), the speed limit sign. Neither needs the other.

For authors of other plugins: all that goes to the display and all answers it
gives pass two entries of HmiMain's method tables, slot 18 of the table at
`09228D8C` and slot 11 of the one at `09226F04` (B1107-501-1121A). This plugin
puts its own functions there, keeps what it found, and calls that for
everything that is not its own; the message that slot 11 gets in `r11` stays
there. A plugin that does the same can be loaded before or after it. One that
insists on finding HmiMain's own functions there has to be loaded first.

## Install and remove

1. Code the car, see above.
2. Take a FAT32 stick (the CIC does not read exFAT) with at least 200 MB free.
   Unpack `bmw-e60-hud-info-1.1-install.zip` from the releases into its root:
   `copie_scr.sh` and the folder `INF` lie at the top.
3. Start the car's electronics and wait until the CIC is fully up, then put the
   stick in. The first time it copies the flash before anything else, which
   takes minutes. The CIC restarts by itself when it is done; take the stick
   out after that.
4. Nothing to see? Check the boxes under [Use](#use), then `INFLOG.TXT` on the
   stick: `fREMOTE_HMI vAKTIV` says that the CIC's coding is right.

To remove the plugin, do the same with `bmw-e60-hud-info-1.1-remove.zip`. Its
`NOINFO.TXT` always wins: delete that file from the stick before you install
again.

Two plugins whose sticks both have a `copie_scr.sh` go in one after the other.

`INFBACKUP/fs0.img` on the stick is a copy of the whole flash, `/dev/fs0`
(128 MB): with a programmer it restores the unit. It holds the car's data, the
VIN among it, and BMW's software: keep it private.

## Status

In use in the author's car, an E63, since 2026-12-29.

- 1.0 showed titles from CarPlay there, side by side with
  [bmw-e60-hud-sli](https://github.com/mr-perfekt/bmw-e60-hud-sli) 1.1. Titles
  from the hard disk and Bluetooth were shown on 2026-12-26 and 27 by an earlier
  plugin that did this and the speed limit sign in one.
- **Incoming calls were not tried in a car yet**, only in the emulator: a
  simulated phone rings at the Combox's own software, and the display's own
  firmware shows it.
- The Combox's USB was not tried in a car at all, and in the emulator only as
  far as being found: neither a stick nor an iPhone, by cable or in the cradle.
  The CIC has the same two players, USB 1 and 2, for a stick and an iPod.
- Before it touches HmiMain, the plugin compares the code it uses with known
  checksums; if one differs, it does nothing.
- If HmiMain ends within 20 seconds of the plugin's start twice in a row, the
  plugin stays off until the stick installs another version.
- Its log, `/mnt/hbdebug/hudinfo/plugin.log`, says when a title was shown and
  where it came from, not the title.

## Build

Needs the QNX Momentics 6.3.2 SDK (gcc 3.3.5 for SH4), installed for a Linux
host, and Docker (on a Mac, Colima will do): the SDK's tools are 32-bit x86
Linux programs and run in a `linux/386` container.

```sh
QNX=~/Documents/QNX/qnx632 ./build.sh
stick/make-stick.sh /Volumes/STICK           # installs build/INF
stick/make-stick.sh /Volumes/STICK remove    # removes it
```

The plugin folder's name must not have more than three letters: HmiMain passes
over longer ones.

| Path | What |
|---|---|
| `src/source.cpp` | the CIC's own players |
| `src/player.cpp` | the track the CarPlay plugin plays |
| `src/display.cpp` | the message to the display, sent through HmiMain's own channel |
| `src/menu.cpp`, `src/settings.cpp` | the boxes in the CIC's menu and what the display says about it |
| `src/plugin.cpp` | the plugin itself |
| `stick/` | the USB stick script |

## Credits

The way to the display and the HmiMain functions for it were found by m-zeb and
Pedro98XX ([bmw-cic-hud-carplay](https://github.com/Pedro98XX/bmw-cic-hud-carplay),
GPL-3.0), JayJay3071 and josemalm32. The sending code follows Pedro98XX's.

GPL-3.0, see `LICENSE`. Not affiliated with BMW.
