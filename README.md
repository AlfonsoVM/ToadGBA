# ToadGBA

**English** · [Español](README.es.md)

![ToadGBA](source/res/ICON0.png)

**A Game Boy Advance emulator for the PSP**, with a clear menu, box art, good colors and
sensible options from the first start. It is a fork of
[FrogGBA](https://github.com/tzubertowski/FrogGBA), which comes from TempGBA and gpSP.

> **Made with AI.** The code is written by Claude and tested on a real PSP by AlfonsoVM.
> [Is it safe?](#is-it-safe-to-install) · [How it is made and checked](#made-with-ai).

**[Download the latest release](https://github.com/AlfonsoVM/ToadGBA/releases)** ·
[What is new](RELEASE.md)

| | |
|---|---|
| ![Game list with box art](documents/images/browser.png) | ![Main menu](documents/images/menu.png) |
| ![Picture options, each with its explanation](documents/images/picture.png) | ![A game at full height](documents/images/game.png) |

*The pictures show test ROMs made for this page. ToadGBA does not include any game.*

## Installation

You need a PSP with custom firmware (CFW), for example 6.61 LME, PRO-C2 or ARK-4.

1. Create the folder `/PSP/GAME/ToadGBA/` on the memory card.
2. Copy `EBOOT.PBP` and `ToadGBA.prx` into it.
3. Start **ToadGBA** from *Game → Memory Stick*.
4. Put your games in `/PSP/GAME/ToadGBA/roms/`, or choose another folder in
   *System → Folders*.

**You do not need a GBA BIOS.** ToadGBA includes a
[free one](https://github.com/Cult-of-GBA/BIOS). If you put your own `gba_bios.bin` next
to `EBOOT.PBP`, it is used instead.

**Updating?** Replace the two files. Your saved games, states and options are kept. See
[what changes when you update](RELEASE.md#when-you-update-from-v1043).

## Features

### Picture

- **Sizes:** full height without stretching or cutting (the default), 150%, original,
  stretched, 4:3, fill, or any size from 50% to 200%.
- **Filters:** Sharp Bilinear, Bilinear and Smooth.
- **Grid** like the one of the GBA screen, in three strengths.
- **Color profiles** of the GBA, the GBA SP and the Game Boy Micro, plus brightness,
  contrast, saturation, temperature and RGB.
- **Presets** that change all of this at once.
- **Frame blending:** copies the slow screen of the GBA, and helps with see-through
  effects. In Auto it turns on only when the game needs it.
- **Settings for one game**, so that each one can have its own picture.
- **Screen light** in more steps than the button of the PSP.
- **Overlays:** borders around the game.

### Speed and battery

- **Smart frameskip:** skips images only when a game is slow.
- **Automatic CPU clock:** slows the PSP down when the game does not need all its speed.
- **Fast forward** at 2x and 3x.

### Saving

- Saved games in the usual `.sav` format, also the ones that come from other emulators.
- 10 save states for each game, with their picture.
- **Automatic state:** go on where you left the game.
- **Open the last game** when ToadGBA starts.

### And also

- Menu in **English and Spanish**, with an explanation of every option.
- **Box art** in the game list.
- **Recent and favorite games**, each in its own tab. L and R change the tab, and the
  triangle adds a game to your favorites or removes it.
- Clock for games such as Pokémon, **sun sensor** for Boktai and **gyroscope** for
  WarioWare: Twisted! with the analog stick.
- Cheats, screenshots and buttons that you can change.

## Controls

| Button | What it does |
|---|---|
| HOME | Menu |
| SELECT + △ | Fast forward: 2x, 3x and normal |
| SELECT + □ | Show the FPS |
| SELECT + up / down | More or less sun, only in Boktai |

You can change or turn off the SELECT shortcuts in *Controls → Shortcuts*, and the rest
in *Controls → Buttons*.

## Box art

Put a PNG with the same name as the game in the `Imgs` folder that ToadGBA creates inside
your games folder:

```
roms/My game.gba
roms/Imgs/My game.png
```

The biggest size is 2048 × 2048. A small image, around 480 × 320, appears sooner.

## Questions

**A game is slow. What can I do?** Keep Frameskip in Smart. In *Picture*, choose the
preset "Fastest". If it is still slow, try CPU clock at 333 MHz in *Speed*.

**Can I use ZIP files?** Yes, but `.gba` files load sooner. On a PSP-1000, a game inside a
ZIP cannot be bigger than 8 MB. The same game as a `.gba` works.

**Which PSP can I use?** It is made for all of them: 1000, 2000, 3000, Go and Street. So
far v1.1 has been tested on a real PSP-3000, and on a PC emulator as a PSP-1000 and a
PSP-3000. If you try another model, [tell us how it goes](https://github.com/AlfonsoVM/ToadGBA/issues).

**Something fails.** [Open an issue](https://github.com/AlfonsoVM/ToadGBA/issues) with the
game, the PSP model, the ToadGBA version (it is at the bottom of the menu) and what you
were doing. Do not attach games.

## Custom overlays

1. Go to **[froggba.onrender.com](https://froggba.onrender.com)**, the converter of FrogGBA,
   and upload a 480 × 272 PNG, with the center transparent.
2. Copy the `.ovl` file that you get to `/PSP/GAME/ToadGBA/overlays/`. The website names the
   folder of FrogGBA, but here it is this one.
3. In the game, press HOME and choose it in *Overlay*.

## Is it safe to install?

**Yes. ToadGBA does not change anything in the system of the PSP.** It is one more program
on the memory card, like a game. It is not a firmware, and it does not install anything in
the console.

- **It does not touch the internal memory of the PSP**, where the system is. Damaging that
  is what can leave a console useless, and ToadGBA has no code that does it.
- **It does not connect to the internet.** It does not send or download anything.
- **It does not force the console.** The highest speed that it uses is 333 MHz, the same
  that Sony allows for games.
- **It only saves its own things:** saved games, states, options and screenshots, in its
  folder, in `/PICTURE` or in the folders that you choose.
- **To remove it, delete its folder.** The system of the PSP is as it was before.

**What if the AI made a mistake?** There can be bugs, as in any program. Usually, a game
looks wrong, is slow or freezes. If it freezes, hold the power switch up until the console
turns off, and turn it on again. What you could lose is the progress of a game, so **keep a
copy of your `.sav` files** before you update.

**You do not have to take our word for it.** All the code is here. Anybody can read it, check
what we say and build their own copy. Download ToadGBA only from
[this page](https://github.com/AlfonsoVM/ToadGBA/releases): copies from other places can be
modified.

<details>
<summary>Details for programmers</summary>

- The code of ToadGBA does not use `flash0:`–`flash3:`, the system registry, the NAND, the
  network or the Wi-Fi.
- The compiled program imports four functions of `sceNetInet` (close, send, receive and get
  the error). The C library of the PSP SDK adds them. The ones that create or open a
  connection are not there, and ToadGBA does not load the network modules.
- The emulator runs in user mode. It includes only one kernel module, `backlight.prx`,
  which reads and changes the brightness of the screen. It is short, it is in
  [`source/prx/backlight`](source/prx/backlight), and it is loaded only if you choose a
  light level.
- If you put `ku_bridge.prx` or `exception.prx` in its folder yourself, it loads them too.
  They do not come with ToadGBA and are not needed.
- The clock is changed with the official function, between 166 and 333 MHz.

</details>

## Made with AI

**The code of ToadGBA is written with AI. You should know it before you try it.**

- **Who writes it:** all the code changes in v1.1 were written by
  [Claude](https://claude.com), the AI of Anthropic. Most of the changes of the earlier
  ToadGBA versions were made with it too. This page and the release notes as well.
- **Who decides:** AlfonsoVM chooses what is done, plays the test versions on a real
  PSP-3000, says what is wrong, and decides what is published. He does not review the code line by
  line.
- **How it is checked:** every change is compiled and passes 38 automatic tests on a PC
  emulator. For v1.1, the beginning of many games was also compared
  automatically with mGBA. This finds
  many mistakes, but not all, and it does not replace playing on a real PSP.
- **What it is built on:** ToadGBA stands on years of work by the people in
  [Thanks](#thanks). The emulator that they wrote is still the base of this one.

Every change is public, with its reason, its risks and what was not tested, in the
[pull requests](https://github.com/AlfonsoVM/ToadGBA/pulls?q=is%3Apr+is%3Aclosed) (in
Spanish). The rules that the AI follows are in [AGENTS.md](AGENTS.md).

## Building

With Docker:

```bash
docker compose build
docker compose run --rm psp-dev
```

You get `build/EBOOT.PBP` and `build/ToadGBA.prx`. There is more in
[BUILD_INSTRUCTIONS.md](BUILD_INSTRUCTIONS.md) and in the
[technical notes](documents/technical-notes.md).

## Thanks

- **[gpSP](https://github.com/HACKERCHANNEL/gpsp)**, by *Exophase*: the original GBA
  emulator for PSP.
- **[gpSP Kai](https://github.com/uofw/gpsp)**, by *takka*.
- **[TempGBA](https://github.com/Nebuleon/TempGBA)**, by *Nebuleon*, *Normmatt* and
  *BassAceGold*, and **TempGBA4PSP-mod**.
- **[FrogGBA](https://github.com/tzubertowski/FrogGBA)**, by *tzubertowski*: overlays,
  recent games and much of the base of ToadGBA.
- **[Cult-of-GBA BIOS](https://github.com/Cult-of-GBA/BIOS)**, by *DenSinH* and
  *fleroviux* (MIT license).
- **[u/austinswagger](https://www.reddit.com/user/austinswagger/)**, from Reddit, who told us that an open source BIOS
  existed. Thanks to that, ToadGBA works without having to look for one.
- *Pokefan531* and *hunterk*, for the color profiles of the libretro shaders (public
  domain).
- **[mGBA](https://mgba.io)**, by *endrift*: the reference to check that games look and
  sound right.

ToadGBA is free software under the [GPL](LICENSE).
