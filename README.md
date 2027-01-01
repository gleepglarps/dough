# Dough

The LG KP500, also called Cookie, running in a browser window. Not a remake of its menus: this is LG's own software, running on an emulated phone. You can touch the screen, press the keys and hear its sounds, and the key lights go on and off when the software says so.

**Dough is an unofficial fan project. It is not affiliated with, endorsed by or supported by LG, and none of LG's files are in it.**

![The phone in its eight colors](docs/phones.svg)

## What you need

**1. LG's firmware file.** It belongs to LG, so it isn't here and can't be. You have to find it yourself:

| | |
| --- | --- |
| Name | `LG_KP500_V10F_06.kdz` |
| Size | 103,284,761 bytes |
| SHA-256 | `07ee51a4754ee196604cd80e490531903714351024658675510e60993de2e3e1` |

Other versions most likely won't start, because addresses inside them differ. Don't run any program that comes with such a file; only the `.kdz` is needed.

**2. [Python](https://www.python.org/downloads/) 3.10 or newer.** The C compiler comes with the packages below.

**3. About 3 GB of disk space** while it's being set up, 1 GB afterwards, and a fairly fast computer. An Intel i5-1035G7 laptop just keeps up.

Made and tested on Windows 11. The code also compiles for Linux and macOS, but nobody has run it there yet. On Linux you also need `cabextract`.

## How to run it

```
python -m pip install -r requirements.txt
```

Put `LG_KP500_V10F_06.kdz` into a folder called `dump` in this project. Then, once:

```
python setup_phone.py
```

It takes about five minutes. After that, each time:

```
python emu/phone.py
```

and open <http://127.0.0.1:8500>. The page can only be reached from your own computer. Close it with Ctrl+C.

## Using it

- **Screen:** press and drag with the mouse or a finger. If it's dark, press a key first. On the lock screen, hold the padlock.
- **Keys:** Call, Multitasking and End below the screen; volume at the left; lock and camera at the right.
- **Phone menu:** call the phone, hang up, or text it from any number or name. What you send from the phone shows up at the corner of the window, and calls you make are picked up after a few seconds, unless you turn that off.
- **SIM card menu:** put in a pretend SIM with your own carrier name, set the signal and battery level, and put in a 2 GB memory card. Add Files puts files from your computer on it; the phone shows them in My stuff, under External memory. Changing the SIM restarts the phone.
- **More menu:** save, restart, color and size. Save makes the phone start from there next time; without it, changes are gone when you stop the program. Restart switches it off and on, and keeps what is in its memory.
- **Real Size** fits the phone to your monitor with the help of a bank card, 1× and 2× are exact to the pixel.
- **Screenshot:** the screen alone at 240 × 400, or the whole phone without a background.

Calls and messages never leave your computer, and calls are silent: there is no voice.

The camera doesn't work, and opening it can hang the phone; Restart gets it back. There's no internet or Bluetooth. The clock starts at 1 January 2009.

## How it works

`emu/core` is an emulator for the phone's chip, an Infineon PMB8877 with an ARM926EJ-S processor, written in C for this project. `setup_phone.py` unpacks the firmware and lets LG's own flashing program write it to a simulated flash chip, so the phone starts the way a real one does. `emu/phone.py` runs it and serves the page `emu/phone.html`.

[NOTES.md](NOTES.md) has everything that was found out on the way, including memory addresses and wrong turns.

## Credits

- Register names of the chip: [siemens-mobile-hacks/hwdb](https://github.com/siemens-mobile-hacks/hwdb)
- Password table for `.kdz` files: [michaelwright235/kdz_decrypt_encrypt](https://github.com/michaelwright235/kdz_decrypt_encrypt) by Michael Wright (MIT); its license is in `tools`
- [Solar icons](https://www.figma.com/community/file/1166831539721848736) by 480 Design (CC BY 4.0), Inter (OFL), Lisse (MIT); their licenses are in `emu/kit`
- Written with Claude Code

## License

Dough's own code is under the [MIT License](LICENSE). The parts named under Credits keep their own licenses.

The license doesn't cover LG's firmware or anything made from it. That software belongs to its owners, and you are responsible for having the right to use your copy. Your `dump` folder holds LG's files and your phone's contents: don't share it.

LG, KP500 and Cookie are trademarks or product names of LG Electronics and are used here only to say which phone this is about. Infineon and ARM are names of their owners too. Dough comes without any warranty and is meant for learning and for keeping an old phone alive.

---

dough because the phone is often called cookie lmao, this project is, as you can infer from the style of writing above, turboclauded, expect no support of any kind, its just me being bored on new year's eve and having tokens to waste, i had this phone as my first phone as a child, don't rely on it, don't eat it, and so on
