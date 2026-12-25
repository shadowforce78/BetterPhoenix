# Internals

How BetterPhoenix puts a button into a native Rust application, and how to repair it when Discord changes.

## What Phoenix is

`Discord.exe` is a single Rust executable of about 570 MB. Its interface uses GPUI, the framework of the Zed editor, and
its window class is still `Zed::Window`. Four facts shape everything else:

- **There is no page to patch.** Elements are Rust values, rebuilt at each render and drawn with Direct3D 11.
- **There are no symbols**, but Rust keeps the source file and line of every possible panic. The executable contains
  about 114,000 of these references, such as `discord-desktop-guild-rail/src/rail/items.rs`.
- **Proxy DLLs do not work.** `DependentLoadFlags` is `0x800`, so static imports are only loaded from System32.
- **Rust has no stable ABI.** Structure layouts can change in any build. They must be read from the machine code, never
  assumed.

## Overview

| File | Role |
|---|---|
| `src/loader/main.cpp` | finds Discord, runs the locator, loads the DLL |
| `src/common/locate.hpp` | finds every address in `Discord.exe`, then cross-checks them |
| `src/common/patch.hpp` | describes the six patches |
| `src/core/dllmain.cpp` | enters Discord and applies the patches |
| `src/core/ui.cpp` | buttons |
| `src/core/host.cpp` | mod engine, on QuickJS-ng |
| `src/core/prelude.js` | builds the `phoenix` object that mods see |
| `src/core/effects.cpp` | image rain |

## Loading

1. The loader looks for a `Zed::Window` whose process is `phoenix-…\discord.exe`. The path check excludes the Zed editor.
2. It analyses that `Discord.exe` on disk and saves the result in `offsets/`, once per version.
3. It sets a `WH_GETMESSAGE` hook on Discord's interface thread, which makes Windows load `betterphoenix.dll` there, then
   posts empty messages (`WM_NULL`).
4. On the first message, the DLL starts the mod thread. Mods run and register their buttons.
5. On a later message, once mods are ready, the DLL applies the patches. It is then on the interface thread, between two
   messages, so none of the patched code is running.
6. The DLL reports the result through a named event, and the loader removes its hook.

Before writing anything, the DLL checks the build identifiers and the original bytes at all six places. If anything is
unexpected, it changes nothing.

## How a button exists

The end of the server list is built from a static table with two entries, *Add a Server* and *Discover*. Each entry is
a key, its length, and a 16-byte item: a type on 4 bytes, then 12 unused bytes.

Discord also has a third tile of the same family, *Download Apps*, which the desktop client never adds to the list. It
is a complete native tile that nothing uses. BetterPhoenix adds one entry of that type per button, and stores the button
number in the unused bytes.

| Patch | Before | After |
|---|---|---|
| table | address of the static table | pointer to the current BetterPhoenix table |
| end of the loop | fixed number of entries | stops at an empty entry |
| drawing a row | calls the tile function | calls `hook_row`, which reads the button number |
| label | translates `DOWNLOAD_APPS` | `hook_text` supplies the button's label |
| icon and id | fixed values | `hook_draw` supplies the button's icon and id |
| click | address of the click vtable | pointer to the button's own vtable |

Discord does the rest: layout, scrolling, hover, tooltip, clicks.

Rules to keep in mind when changing this code:

- **Data given to Discord is never modified or freed.** Discord keeps pointers to labels, ids and tables. A change
  publishes a new copy, at the cost of a few dozen bytes.
- **Ids are exactly 13 characters**, like `rail-download`. Discord compares and copies that length without checking it.
- **JavaScript never runs on the interface thread.** A click only adds an entry to a queue. A slow mod cannot freeze
  Discord.
- **Patched instructions reach 2 GB at most**, so the shared data and the jump stubs are allocated just below the
  executable.

## Finding addresses

`locate.hpp` contains no address. It searches for byte signatures in which everything that moves between builds is a
wildcard, and then checks what it found:

- the table must contain the string `rail-add`;
- the tile must use the ids `rail-download` and `DOWNLOAD_APPS`;
- the row must call the function that contains that tile;
- the click vtable must have a plausible size and alignment, and point into code;
- the list pointer and its length must be next to each other;
- in the icon table, the number used by the tile must be named `Download`, and the one used by *Discover* must be
  `Compass`.

A signature must match exactly once. Otherwise the search stops and names the step that failed.

### Tested versions

| Discord | Build id | Result |
|---|---|---|
| 2.0.101989 | `061fbae0-21f07000` | reference build for the emulator tests |
| 2.0.102170 | `cd130163-21f0d000` | found automatically, works |

Between these two versions the server list code stayed at the same addresses and only data moved. The signatures have
not yet faced an update that recompiles this code differently.

## When an update breaks it

1. Run `BetterPhoenix.exe --check` and note the step it names.
2. Get the new `Discord.exe`. Do not publish it or commit it.
3. Start from what changes least: strings such as `rail-add`, then source paths, then the shape of the code.
4. Find the code again with the method below, and widen the signature instead of replacing it when you can, so that
   older versions stay supported.
5. Run the emulator tests on both the old and the new executable.
6. Add the version to the table above.

### The method, from nothing

1. List the `.rs` paths in `.rdata` to find the module you want.
2. Find the `Location` structures that point to them: path pointer, length, line, column, 24 bytes in total.
3. Scan `.text` for `lea reg, [rip+disp]` instructions whose target is one of these structures.
4. Use `.pdata` to find the function that contains each reference. You now know which source file each function comes
   from.
5. Disassemble the candidates and annotate strings and calls. Ids such as `rail-home` identify the row renderer.
6. Read layouts in the code. For example, `shl rcx, 4` before an access means 16-byte elements.
7. Choose the smallest possible change: data rather than a constant, a constant rather than a hook.

Python with `pefile` and `capstone` is enough. Scanning the 330 MB of code is much faster in C.

## Tests

| Test | Covers | Runs in CI |
|---|---|---|
| `tests/host_test.cpp` | mod engine: isolation, limits, timers, storage, reload | yes |
| `tests/locate_test.cpp` | address search on a real executable | no |
| `tests/emulate.py` | compiled button code against Discord's own code, in the Unicorn emulator | no |

The last two need a copy of `Discord.exe`, which cannot be distributed. Run them on Linux or WSL before changing
`locate.hpp`, `patch.hpp` or `ui.cpp`:

```bash
pip install ziglang unicorn pefile capstone
g++ -std=c++20 -O2 tests/locate_test.cpp -o /tmp/locate
/tmp/locate Discord.exe /tmp/offsets.txt
python -m ziglang c++ -target x86_64-windows-gnu -O2 -std=c++20 -shared -o /tmp/ui_shim.dll tests/ui_shim.cpp src/core/ui.cpp
python tests/emulate.py Discord.exe /tmp/offsets.txt /tmp/ui_shim.dll
```

Neither test covers rendering or loading the DLL. Check both in Discord.

## Adding to the API

1. Add a native function to `host.cpp` and register it in `natives`. Check every argument there: it is the security
   boundary.
2. Expose it in `prelude.js`.
3. Document it in `phoenix.d.ts` and `docs/writing-mods.md`.
4. Add a test to `tests/host_test.cpp`.

Existing API behaviour must not change under `"api": 1`. A mod must never receive memory access, raw network access, the
account token, or a path outside its folder.
