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
| `src/loader/main.cpp` | commands, waits for Discord, runs the locator, loads the DLL, downloads updates and themes |
| `src/loader/window.cpp` | the window and its four buttons |
| `src/loader/setup.cpp` | copies BetterPhoenix to the user's folder, starts it with Windows, removes it |
| `src/common/release.hpp` | which release is the newest |
| `src/common/locate.hpp` | finds every address in `Discord.exe`, then cross-checks them |
| `src/common/patch.hpp` | describes the patches: six for the buttons, fourteen for the three settings tabs, five for the themes, one for the account row, one for the top of the server list, one for the tooltips, one for the menu of a member, one for the menu of a channel, one for the lines above the microphone, one for typing, two for long messages |
| `src/core/dllmain.cpp` | enters Discord and applies the patches |
| `src/core/ui.cpp` | buttons |
| `src/core/account.cpp` | buttons next to the microphone, lines above it, the *Share my activity* setting, and marking servers as read |
| `src/core/media.cpp` | what plays on this computer, asked to Windows |
| `src/core/details.cpp` | lines that mods add to the tooltips of the servers |
| `src/core/member.cpp` | permissions, in the menu of a right click on a member or a channel |
| `src/core/split.cpp` | sends a message that is too long in several ones |
| `src/core/element.hpp` | layout of Discord's own elements, shared by the files that build some |
| `src/core/glass.cpp` | the picture of a theme, behind Discord's window |
| `src/core/page.cpp` | the *BetterPhoenix*, *Mods* and *Themes* tabs in the user settings: text, buttons and cards |
| `src/core/box.hpp` | a `div` of Discord and its styles, for everything we draw |
| `src/core/manager.cpp` | what the *Themes* tab shows, and what its buttons do |
| `src/core/dialogs.cpp` | the small windows of the manager: text, colour, file |
| `src/common/theme_edit.hpp` | the block that the theme editor writes in a `.css` file |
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

Before writing anything, the DLL checks the build identifiers and the original bytes at every place. If anything is
unexpected, it changes nothing.

## Installing and updating

Everything goes to `%LOCALAPPDATA%\BetterPhoenix`, with one value in `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` and one shortcut in
the Start menu. `version.txt` holds the installed version, and says that BetterPhoenix is installed.

- **The watcher** is `BetterPhoenix.exe --watch`, started by Windows. It holds the mutex `Local\BetterPhoenix_watcher`, and ends when the event
  `Local\BetterPhoenix_watcher_stop` is set. It gives up after two crashes of Discord within a minute of the mods starting.
- **Files in use** can be renamed but not replaced: they become `*.old-*`, deleted at the next start. When uninstalling, they go to the temporary folder.
- **Mods**: `tools/build.py` puts the names of the mods of the archive in the executable. Only those are replaced, in `_name` if the user disabled them.
  Other mods, `themes` and `data` are copied at the first install only, if the executable was used from a folder of BetterPhoenix, and never replaced.
- **The installer and the updates** are the same code. `BetterPhoenixSetup.exe` is a copy of `BetterPhoenix.exe`, which needs no other file. It reads the list of releases from GitHub, takes the newest `BetterPhoenix-<version>.zip` whose tag is `v<version>` and which has a `.sha256`
  file, checks the hash, extracts it, then runs `--install` from the new version and opens its window with `--updated`. Every release must keep these
  names and these two commands. A build without a version (`dev`) is never updated.
- **`--dev`** stops the watcher, waits for a Discord without mods, puts those of its own folder in it and ends. Nothing is written outside of that folder.
- The hash finds a damaged download. It does not protect against someone who controls the GitHub account: the files are not signed.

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

## How the settings tab exists

The user settings have the same kind of leftover: page number 0, *Profiles*. No section lists it, a filter always hides
it, and its content is an empty `div`. Discord already skips its loading step and its usage event, so opening the tab
reports nothing. BetterPhoenix takes this page over.

| Patch | Before | After |
|---|---|---|
| section table (three places) | address of the static table | our copy, where the last section also lists page 0 |
| icon table | address of the static table | our copy, where page 0 has the `PuzzlePiece` icon |
| label | translates `USER_SETTINGS_PROFILES` | returns the text `BetterPhoenix` |
| visibility | page 0 is never visible | page 0 is always visible |
| content | turns the empty `div` into an element | `hook_page` fills the `div` with text first |

`hook_page` calls Discord's own functions for the layout and the text. Each of them takes ownership of its input, as a
Rust move does, so a value is used exactly once. The strings are of the `&'static str` kind, which Discord never frees.
The mod thread prepares the text and publishes it as a whole; the interface thread only reads it.

The *Themes* tab does the same with page 25, *Phoenix Dev*, which is already in the last section but only shown to Discord's
developers. Opening it loads nothing and sends no event either, like page 0. Three more patches: its label, a stub at the
start of the filter that answers "visible" for this page only, and its content, which sets a flag and jumps to the content
of page 0. `hook_page` reads the flag to know which text to draw.

The *Mods* tab uses page 24, *Developer Options*, only shown to Discord's staff. It needs more care:

- opening it sends an event, `developer_options_panel`. That code is replaced by a jump to what page 0 does: nothing;
- it belongs to the *Staff Only* section, which would then appear with a single page. Our copy moves it to the last section;
- the menu of the cog, at the bottom left, has a second copy of the section table. It now reads ours, so it lists the three
  tabs too.

Its buttons rename the folder of the mod, `_` in front meaning disabled, on the thread that runs the mods. There is no other
list of disabled mods to keep in step. Without this page, the mods are listed in the first tab.

The buttons are Discord's own button component. `hook_page` calls its constructor with an id and a label, sets three fields
(click handler, look, size), and turns it into an element. The handler is a `Rc<dyn Fn>` that we lay out ourselves: a count
that starts far from zero, so that Discord never frees it, and a table whose call entry is our function. That function only
queues the click. The manager's own thread opens the windows, changes the files of the `themes` folder, and the hot
reload does the rest. Downloads are done by `BetterPhoenix.exe --theme`, started without a window: the DLL has no network code.

The buttons are optional too: without them, the tab only has text.

The cards are ordinary `div`s. Discord's functions make the layout, and `box.hpp` writes the rest directly in the style of
our own `div`, never in one of Discord's:

| Field | Content |
|---|---|
| `background` | 0x48 bytes. Kind 0: a colour at +8. Kind 1, a linear gradient: angle at +0x18, then two times a colour and its position, at +0x1c and +0x30 |
| `border_widths`, `corner_radii` | four lengths: kind 0 for pixels, then the number |
| `border_color` | 1, then a colour |
| colour of a text, at +0x2d8 | one of the theme (1 `text-strong`, 3 `text-muted`...), or 10 and the `0xRRGGBBAA` that follows |

A colour in a style is four numbers from 0 to 1: hue, saturation, lightness, opacity. The locator reads where the fields are in
the code that prints a style with their names, then checks that Discord's own functions write them this way, that the code
that prints a background calls kind 1 `LinearGradient`, and that the drawing of a text handles 10 as expected. If anything
differs, each card becomes the lines of text it stands for (`plain` in `page.cpp`).

To see the cards without Discord, set `BP_CARDS=cards.json` and run `tests/emulate.py`: it writes the tree of elements with
their styles.

The tabs are optional. If any address of the first one is missing, they are all saved as zero, the loader says which step
failed, and the buttons are installed without tabs. If only the second page is missing, the themes are listed in the first tab.

## How themes work

Discord's four built-in themes (dark, light, midnight, darker) are one static table, filled once at startup from a JSON
file embedded in the exe. Each theme is a header, 752 colours as `0xRRGGBBAA`, a saturation and an id. The colours are
sorted by name, and the names are those of the web client's CSS variables. That is what makes BetterDiscord themes
usable.

| Patch | Before | After |
|---|---|---|
| theme table (three functions) | address of the static table | pointer to the current table: Discord's, or our copy |
| appearance settings of a window | nothing to do if the theme id is the same | always applied again |
| drawing of the server list | called directly | a stub first saves the address of gpui's `App` |

A theme change goes through three steps:

1. `theme_scan` (theme thread) reads the files, computes the colours with `css.cpp`, and publishes a new copy of the
   table. About 12 KB are lost each time, because Discord may keep pointers to the old copy.
2. It posts a message to a hidden window that belongs to Discord's interface thread.
3. `theme_refresh` runs there, between two messages. It calls the function Discord uses when the appearance settings
   change, which gives every window its theme again.

`App` lives in a `RefCell`. The stub saves the borrow counter along with the address: it must be -1 while Discord draws,
and 0 when we use it. Otherwise nothing is called and the message is sent again later.

Before anything is patched, `theme_init` compares the 3008 colours in memory with the embedded JSON. This proves the
order, the format and that the table is filled. Themes are optional, like the settings tab.

### Picture behind Discord

Discord's renderer can draw on a transparent surface: each frame it reads the "background appearance" of the window and
clears with `0,0,0,0` instead of white. `glass.cpp` uses that, without any patch:

1. The theme thread decodes the picture and shows it in a window of ours, right behind Discord's: same place, same size,
   never in the taskbar, and it takes no click. It cannot be a layer inside Discord's window: Discord already uses both
   DirectComposition places, over and under.
2. On Discord's thread, `glass_open` calls Discord's own `set_background_appearance(window, 1)`. The window state comes
   from `GWLP_USERDATA`, as in Discord's window procedure, and must contain the handle of that very window.
3. `theme_refresh` publishes the second table that `theme_scan` prepared, where the large backgrounds are translucent.

Without a picture, the opaque table is published first, the windows become opaque, then our windows go. New windows, moves
and size changes are followed with `SetWinEventHook`, and the order of the windows is checked every second. Theme files are untrusted: a picture can only be a plain file name in
the themes folder.

`css.cpp` is a small CSS reader: comments, nested blocks, the cascade for selectors that target the whole page, `var()`
and colour functions. Theme files are untrusted, so every recursion and expansion is bounded. `@import` is only followed
by `BetterPhoenix.exe --theme`, over https, once. The DLL has no network code.

## The account row and the activity setting

**Buttons.** One function builds the row at the bottom left, and adds the microphone to it. That call is the only patch:
`hook_append` adds our buttons, then does what the call did. The row is not made of GPUI elements, but it accepts a
*component*: a name and a closure that returns an element. Discord wraps the outline of a message the same way, which
gives the three functions we need. The buttons are Discord's own, with an icon only, like its closing crosses.

The name of the component contains a version number. It changes with every update, so that nothing drawn from the old
buttons is kept.

**Setting.** BetterPhoenix never talks to Discord's servers and never sees the token. It calls the functions behind
Discord's own settings pages, on the interface thread, between two messages:

1. The account is found from the view of the server list. Its two numbers are saved at each draw, along with `App`. This
   gives the account of the window, even with several of them.
2. Reading takes the same lock as the *Activity privacy* page, and asks for the same key as its switch.
3. Writing gives the name `status.show_current_game` and a boolean to the function that saves a setting by name.

The locator only accepts this if both ends meet: the code that handles that name must write the byte that the switch
reads. The setting is read every second, because it can change elsewhere. Writes are limited to one per second.

The API is deliberately limited to this setting. Giving mods a way to write any setting would let them change who can
contact the user, for example.

**Above the server list.** One function draws the whole list and returns a `div`. Its only call is patched: `hook_rail` calls
it, then returns another `div`, a column with our small buttons first and Discord's list below, in the height that is
left. The list is not modified. Without buttons, nothing is added at all.

The layout uses five of Discord's small style functions. Each one writes a single field, so the locator checks which one:
gpui can print a style, and that code pairs each field with its name (`justify_content`, `padding`...).

### Lines above the microphone

The card at the bottom left is a column: the call in progress when there is one, then the row with the microphone, added
last. The call that adds this row goes to `hook_panel`, which first adds one more component, made like the one of the
buttons. It draws a column of lines, and the card grows upwards.

The locator starts from the function that builds the row, follows it to the only one that receives it, and checks that this
one names `user-panels` and ends with the call. The styles that have no simple function of their own (padding, sharing the
width) are written in the style of our own divs, at the places that Discord's names for these fields give.

### Music

`media.cpp` uses `GlobalSystemMediaTransportControlsSessionManager`, from Windows, on a thread of its own that starts when a
mod first uses `phoenix.media`. It looks once a second, and more often after a command. There is no account, no token and no
request to Spotify. The compiler has no headers for it, so the functions are called by their place in the tables, taken from
the Windows SDK.

## Typing notices

Discord calls one function each time the text of a message changes. It asks another one whether the others must be told
now: at most every 8 seconds, for a notice that lasts 10. That second call is the only patch. A stub looks at one byte in
the cave: 0, it goes on to Discord's function; 1, it does the same but says that the text is empty. Discord then forgets
its last notice and sends nothing, exactly as when the user clears the text. Nothing is blocked after the fact, and the
first notice after turning it off goes out normally.

The locator follows the answer up to the request: the code after a "yes" must come from `client/src/ops/typing.rs`, and
start a task that uses the address `/channels/…/typing`. The byte is 1 as long as one running mod asks for it.

## Long messages

When Enter is pressed, one function (`chat/pane_submit.rs`) reads the text box, asks for a plan, and follows it: send, run a
command, or refuse because the text is too long. The refusal calls a function that opens a window. That call is the first patch: a
stub adds the window, which it reads in the frame of the caller, and jumps to `hook_refuse`.

The hook cuts the text (`split_text`), puts the first piece in the text box, and calls the same function again. Discord then does
everything it does for any message: checks, slow mode, replies, attachments, its own queue. It empties the box before it returns
when the message is gone, which is how we know. Then comes the next piece, five times at most. The rest goes back to the box, and we
only remember its last characters: a text that ends the same way, in the same channel, is sent one piece at a time.

- The limit applies to the text once emoji and mentions are replaced, which can be longer than what is in the box. A piece that is
  refused comes back to our hook, which only takes note of it: the piece is then made shorter.
- If the box is not empty after a piece, Discord kept it: we stop, and put back everything that was not sent.
- Nothing is sent if the text starts like a command: `/` and a name, but not `//` nor `/usr/bin`. No piece starts like that either, nor with `s/` or `+:`, which mean something for Discord.
- A pasted text of more than 4,000 units never reaches the box: Discord makes `message.txt` out of it. The second patch is the question
  it asks at that moment. `hook_paste` answers no while a mod splits messages, up to 40,000 units.
- To replace the text we use the closure that Discord uses to give back a message that could not be sent. It copies the text.

The locator starts from that closure: the type of the box is checked by its name, and the submit function must read the same box in the
same way. The refusal must be the third answer of its switch, and the plan must make that answer after comparing with a limit of 2,000
or 4,000. For a pasted text, the question must count like that plan does, and be asked by the function that writes the name
of the file and changes the same box.

## Marking servers as read

No patch here: `servers_read` calls the four functions that *Mark As Read* calls in the menu of a server, in the same order,
on the interface thread and between two messages. The first one takes a list of servers, finds what is unread in them and
updates Discord's state. The second one refreshes the interface. The third one queues the requests: Discord removes the
duplicates and sends them by groups of 100 itself. The last one frees the list.

Discord does this for one server or for a folder. We give it all of them. Their numbers are copied from the hash table of
the servers, with the lock that Discord uses to read it. The code that looks for an entry in that table tells its place,
and the size of its entries. If the number of entries found is not the one that the table announces, nothing is done.

The locator needs at least three menus or shortcuts that contain the same sequence with the same functions. It then
follows the list down to the two functions that look for a server by its number, and they must agree on the table.

It cannot be undone, so the engine refuses it outside of a click, whatever the mod does.

## Server details

Discord fills the tooltip of a server with a Rust closure: it gets the client and the number of the server, and returns an
element, or nothing. The instruction that loads the table of that closure (`lea`) is patched to read a pointer instead
(`mov`), and gets our copy of the table, where the three ways to call it are ours. They call the original, then put its
answer and our lines in a column. When no mod asks for a line, the answer of the original goes through untouched.

The values are read in Discord's own state, with the lock that the original also takes just after. JavaScript never gets
them. Where they are is not guessed from their value: when Discord saves a server to disk, it writes the name of each
field next to its place. The locator reads that code (`owner_id`, `premium_subscription_count`, `preferred_locale`,
`member_count`, `joined_at_ms`), then checks that the code that uses the table of the servers reads the same places. The
owner and the roles are checked once more against the function that computes permissions, which starts by comparing the
user with the owner. The creation date is part of the number of the server.

Each text is kept forever, once: Discord may still point to it. That is a few bytes for each server you point at.

## Permissions of a member

Discord makes the menu of a right click in three steps: it writes down what the menu must have, with the ids of the server and
of the user; one function turns that into a list of rows; another removes the lines that separate nothing. The call to the
second one is the patch: `hook_rows` calls the original, then adds a line and a row to the list, with Discord's own function to
make the list grow, since Discord frees it. Menus of private messages have no server, and are left as they are.

A row is 0x220 bytes: what it is, a closure, and its look, which Discord's own code makes from a label. A row that opens
another menu has a closure that returns the list of its rows. Discord calls it when that menu is needed, then uses the same
code at every level, so menus can be nested. Ours are static objects: a kind and a number, a table with nothing to free, and a
count of references that starts too high to reach zero. They read a copy of the roles made at the right click.

The permissions are computed like Discord does: everything for the owner, else what @everyone and the roles of the member
allow, and everything if that includes *Administrator*. Several pieces of code must agree before anything is installed:

- the code that checks what a member may do gives the list of members, and their roles. It must read the owner and the roles
  of the server where the tooltips already found them;
- the function it calls gives the size of a role and its permissions;
- the code that saves a role to disk names each field: `permissions` must be at the same place, `name` and `position` come
  from there.

The roles are read under Discord's lock, and nothing is asked to the network. A member that Discord has not loaded is shown as
not known, rather than with the permissions of everybody. The emulation compares the result with Discord's own function.

### Permissions of a channel

The menu of a channel is made by one function, which ends by handing its rows to another one that removes useless lines. That
last call is patched. The channel is not one of its arguments, so our relay reads it, with the app, from the frame of the
function that calls: the locator checks that this place is written once, at the start. Our two rows are added before the call.

What a channel changes is a list of `{ id, allowed, denied, role or member }`. Where it is and the order of the fields come from
the code that saves a channel to disk, which names them. The type of the channel must be where the tooltips found it, and the code
that computes what a role may do in a channel must read the same fields. Discord only sends the names of the members it needs:
the others are shown as not known.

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

For the settings tab:

- every section must have a `USER_SETTINGS_` name (or `BILLING`), and none may already list page 0;
- the icon table must give `User`, `PaintPalette` and `Language` to pages 0, 11 and 15;
- page 0 must have the label `Profiles`, and an empty `div` created in `settings/user/host/section.rs`;
- the text styles must have the expected names, and the text component the expected size;
- the two `flex` functions must write to neighbouring fields.

For the buttons of the tabs:

- the constructor must match once and set the handler, look, size and *disabled* fields where we expect them
- many copies of `on_click` must write to the same handler field
- the conversion to an element must take a value of the same size and name the type `mana_gpui::components::button::Button`

For the picture behind Discord:

- the setter must hand the window over to code of `window.rs` that names `SetWindowCompositionAttribute`
- the function that draws a window must read the same byte and give it to the renderer

For themes:

- the three readers must agree on the table, its size and its "filled" flag, and nothing else may use the table;
- the size must match a sorted table of names that contains `background-base-low`;
- the code that applies a window's theme must use the same getter twice, a setter that calls one of the readers, and be
  reached from the function of `appearance.rs` that goes through the windows;
- the function that draws the server list must have a single caller.

A signature must match exactly once. Otherwise the search stops and names the step that failed.

### Tested versions

| Discord | Build id | Result |
|---|---|---|
| 2.0.101989 | `061fbae0-21f07000` | reference build for the emulator tests |
| 2.0.102170 | `cd130163-21f0d000` | found automatically, works, settings tabs and theme colours included; background picture included |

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
| `tests/css_test.cpp` | theme files: colours, cascade, variables, damaged files, `@import`, theme editor | yes |
| `tests/split_test.cpp` | where long messages are cut, on chosen and random texts | yes |
| `tests/release_test.cpp` | order of the versions, choice of the update | yes |
| `tests/setup_test.cpp` | install, update with files in use, uninstall, in a temporary folder | yes, on Windows |
| `tests/locate_test.cpp` | address search on a real executable | no |
| `tests/emulate.py` | compiled buttons, settings tab (clicks included), theme and activity code against Discord's own code, in the Unicorn emulator | no |

The last two need a copy of `Discord.exe`, which cannot be distributed. Run them on Linux or WSL before changing
`locate.hpp`, `patch.hpp`, `ui.cpp`, `page.cpp` or `theme.cpp`:

```bash
pip install ziglang unicorn pefile capstone
g++ -std=c++20 -O2 tests/locate_test.cpp -o /tmp/locate
/tmp/locate Discord.exe /tmp/offsets.txt
python -m ziglang c++ -target x86_64-windows-gnu -O2 -std=c++20 -shared -o /tmp/ui_shim.dll tests/ui_shim.cpp src/core/ui.cpp src/core/page.cpp src/core/account.cpp src/core/details.cpp src/core/member.cpp src/core/split.cpp src/core/theme.cpp src/core/css.cpp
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
