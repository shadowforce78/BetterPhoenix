# Writing mods

A mod is a folder with a `mod.json` file and some JavaScript. You need no build tools, and no knowledge of memory
patching.

## Your first mod

Click **Open mods folder** in BetterPhoenix, and create `hello/` there with two files. (From a copy of the repository, use its `mods` folder and `python tools/build.py --dev`.) The folder name is the mod's id: lowercase letters, digits, `-` and `_`, 40
characters at most.

`mod.json`:

```json
{
  "name": "Hello",
  "version": "1.0.0",
  "author": "You",
  "description": "Says hello.",
  "api": 1,
  "main": "index.js"
}
```

Only `"api": 1` is required. `main` defaults to `index.js`.

`index.js`:

```js
/// <reference path="../../phoenix.d.ts" />

let count = phoenix.storage.get('count', 0);

phoenix.ui.addServerButton({
    label: `Hello (${count})`,
    icon: 'Star',
    onClick(button) {
        count++;
        phoenix.storage.set('count', count);
        button.label = `Hello (${count})`;
        console.log('Hello!');
    },
});
```

The name, version, author and description of `mod.json` are shown in the *Mods* tab of Discord's settings, where the mod can
be disabled. Disabling it renames its folder to `_hello`; its stored values are kept.

The first line is optional. It gives you autocompletion in VS Code.

**Save, and the mod reloads by itself** within a few seconds, without restarting Discord. If the list does not change,
switch to another server so that Discord redraws it. `console.log` and errors go to `betterphoenix.log`.

## API

### `phoenix.ui.addServerButton({ label, icon, onClick })`

Adds a button at the bottom of the server list and returns it.

| Option | Type | Notes |
|---|---|---|
| `label` | string | tooltip, 1 to 100 bytes in UTF-8 |
| `icon` | string | icon name, `PuzzlePiece` by default |
| `onClick` | function | receives the button |

The returned button has `label`, `icon` and `onClick`, which you can assign at any time, and `remove()`. All mods share
32 buttons; adding one more throws an error.

### `phoenix.ui.addAccountButton({ label, icon, danger, onClick })`

Adds a button at the bottom left, before the microphone one. Same options as above, plus `danger`: `true` makes it red,
like the microphone button when it is off. The label is not drawn: it is there for screen readers.

The returned button also has `danger`, and `update({ label, icon, danger })` to change several things at once.

All mods share 8 of these buttons. On a Discord version where this row is unknown, the button goes to the server list
instead, without the red.

### `phoenix.ui.addTopButton({ label, icon, danger, onClick })`

Adds a small button (24 pixels) above the server list. Same options and same returned button as `addAccountButton`; the
label is not drawn here either.

All mods share 4 of these buttons, two per line. On a Discord version where this is not possible, the button goes to the
bottom of the server list instead, without the red.

### `phoenix.ui.addPanel({ title, text, buttons })`

Adds a line above the microphone: a title in bold, a second line of text, and up to 5 buttons on the right, each with a
`label`, an `icon`, `danger` and an `onClick`. Texts that are too long are cut with "...". There is room for 3 panels in
total, shared by all mods. `update` changes what you give it, and `remove` takes the panel away:

```js
const panel = phoenix.ui.addPanel({
    title: 'Focus',
    text: '25 minutes left',
    buttons: [{ label: 'Stop', icon: 'XLarge', onClick: panel => panel.remove() }],
});
panel.update({ text: '24 minutes left' });
```

`phoenix.ui.hasPanels` is `false`, and `addPanel` throws, when this version of Discord is not supported.

### `phoenix.media`

What plays on this computer, in any program that tells Windows about it: Spotify, most players, browsers. This is what the
volume panel of Windows shows. `players` is the current list, and `onChange` calls you with it each time something changes.
Each player has `app`, `title`, `artist`, `playing`, `canToggle`, `canNext` and `canPrevious`:

```js
phoenix.media.onChange(players => {
    const spotify = players.find(p => /spotify/i.test(p.app));
    console.log(spotify ? `${spotify.artist} - ${spotify.title}` : 'nothing');
});
```

`toggle(player)`, `next(player)` and `previous(player)` do what the buttons of the player do. Windows has no volume, no
playlist and no search for this. See `mods/music-controls`.

### `phoenix.activity`

The *Share my activity* setting of the account: whether others see the game you are playing.

| Member | Notes |
|---|---|
| `shared` | `true`, `false`, or `null` when it is not known yet or not available |
| `setShared(value)` | changes it, `true` or `false`. Discord saves it, so it applies to all the user's devices |
| `onChange(handler)` | called after each change, wherever it was made. Returns a function that stops it |

`setShared` returns before the setting has changed: update your interface in `onChange`. There is at most one change per
second, and only the last request counts. Change it only when the user asks, for example in a click.

`mods/game-activity-toggle` uses both of these.

### `phoenix.servers.markAllRead()`

Marks every server as read, muted ones included, like *Mark As Read* in Discord's menu does for one server. Private
messages are left alone. Returns a promise of the number of channels and events that were unread.

It cannot be undone, so there are rules: it only works while one of your `onClick` handlers runs, before any `await`, and
at most once every 5 seconds. Otherwise the promise is rejected. Ask the user to confirm first, like `mods/read-all`, where
the first click only turns the button red.

### `phoenix.servers.setDetails(lines)`

Adds lines to the tooltip that Discord shows when you point at a server. Each line has a `show`, what to write, and a
`text`, where `{}` is replaced with the value:

```js
phoenix.servers.setDetails([
    { show: 'owner', text: 'Owner: {}' },
    { show: 'members', text: '{} members' },
]);
```

| `show` | Value |
|---|---|
| `owner` | name of the owner. Only when Discord already knows them: nothing is asked to the network |
| `created`, `joined` | dates, written the way Windows is set up |
| `members` | how many members, online or not |
| `channels` | how many channels, without categories and threads |
| `roles` | how many roles, without `@everyone` |
| `boosts` | how many boosts |
| `language` | language of the server, unless it is `en-US`, what every server has until someone changes it |

A line whose value is unknown or zero is left out. The mod never sees the values: BetterPhoenix writes them itself.

Each call replaces the lines of your mod, 10 at most, and an empty list removes them. `phoenix.servers.hasDetails` is
`false`, and `setDetails` throws, when this version of Discord is not supported.

### `phoenix.servers.setPermissionsMenu(menu)`

Adds the permissions of a member to the menu that opens with a right click on them, on a server. The mod says once what to
write; BetterPhoenix reads the roles when the menu opens:

```js
phoenix.servers.setPermissionsMenu({
    label: 'Permissions',
    groups: [
        { label: 'Moderation', permissions: { KICK_MEMBERS: 'Kick Members', BAN_MEMBERS: 'Ban Members' } },
        { label: 'Text', permissions: { SEND_MESSAGES: 'Send Messages' } },
    ],
});
```

Each group becomes a menu with only what is allowed, and is left out when nothing is. The names on the left are those of
Discord: `phoenix.d.ts` has them all, and an unknown one throws. The last menu lists the roles of the member, the highest one
first, with what each one allows. The other texts can be changed too: `owner` and `administrator` (they can do everything),
`unknown` (Discord has not loaded that member), `none` (nothing is allowed) and `roles`.

These are the permissions of the whole server: what a channel changes is not counted.

The same menu is added to channels, categories and threads (a thread has the permissions of its channel). There, it lists the
roles, then the members, for whom the channel changes something. Each one opens the permissions it allows, then those it
denies, with `allowed` or `denied` in front (`✓` and `✕` unless you change them). `same` is shown when it changes nothing.

The mod never learns who or what was clicked. Only one mod at a time can use this menu, the next one gets an error; `null` gives it back. `hasPermissionsMenu` is `false`
when this version of Discord is not supported. See `mods/permissions-viewer`.

### `phoenix.typing`

"... is typing", as the others see it when the user writes.

| Member | Notes |
|---|---|
| `hidden` | whether this mod hides it: `true`, `false`, or `null` when it is not available |
| `setHidden(value)` | `true` or `false`. Applies at once, in every conversation |

It stays hidden as long as at least one mod asks for it, and comes back when the mod is disabled. It is not kept between
launches: save the user's choice in `phoenix.storage`, like `mods/invisible-typing`. A mod never learns that the user is
typing, nor what.

### `phoenix.messages`

What happens when a message is too long for Discord: more than 2,000 characters, or 4,000 with Nitro.

| Member | Notes |
|---|---|
| `canSplit` | `false` when this version of Discord is not supported |
| `split` | what this mod asked for, or `null` |
| `setSplit(count)` | sends the text in several messages. `count`, from 1 to 5, is how many one press of Enter may send. `null` turns it off |

The text is cut between two paragraphs, else two lines, sentences or words, and a block of code is closed then opened again. What is
left after `count` messages stays in the text box: each press of Enter then sends one more, so the user stays in control. If Discord
keeps a piece, because of slow mode for example, everything that was not sent goes back to the box.

Without a mod, Discord turns a pasted text of more than 4,000 characters into a file, `message.txt`. While a mod splits messages, that text
goes to the text box instead, up to 40,000 characters.

When several mods ask for it, the lowest number counts. A mod never sees the text, and cannot send a message itself. See `mods/split-large-messages`.

### `phoenix.ui.icons`

The names of all usable Discord icons. To see them, run `console.log(phoenix.ui.icons)`: long messages are cut in the log
at about 4,000 bytes, so filter the list first:

```js
console.log(phoenix.ui.icons.filter(name => name.includes('Emoji')));
```

Discord can rename or remove an icon in any update. An unknown name throws an error.

### `phoenix.effects.rain({ image, count, size })`

Makes an image fall over the Discord window. Clicks go through it.

| Option | Type | Notes |
|---|---|---|
| `image` | string | path inside the mod folder; PNG with transparency works best, 2048 × 2048 at most |
| `count` | number | 1 to 400, 40 by default |
| `size` | number | average length of the longest side in pixels, 8 to 256, 60 by default. Copies vary around it |

At most 400 images are on screen at once.

### `phoenix.storage`

Values kept between launches, up to 1 MB per mod. Anything JSON can represent is accepted.

| Method | Notes |
|---|---|
| `get(key, fallback)` | returns a copy, or `fallback` if the key does not exist |
| `set(key, value)` | written to disk immediately |
| `delete(key)` | |
| `keys()` | array of strings |

### Information

| Property | Example |
|---|---|
| `phoenix.apiVersion` | `1` |
| `phoenix.discordVersion` | `'2.0.102170'` |
| `phoenix.mod` | the contents of `mod.json`, plus `id` |

### Standard JavaScript

Modern JavaScript works: modules, classes, promises, top-level `await`. Also available are `setTimeout`, `setInterval`,
`clearTimeout`, `clearInterval` and `console` (`log`, `info`, `debug`, `warn`, `error`).

You can split a mod into several files with relative imports:

```js
import { colours } from './lib/colours.js';
```

## Differences from BetterDiscord

BetterDiscord plugins do not run here. Phoenix is not a web page, so there is no `document`, no CSS, no React and no
webpack modules. There is also no Node.js: `require`, `fs` and npm packages that need them are not available. Pure
JavaScript libraries work if you copy them into the mod folder.

## Limits

Mods are isolated so that installing one does not put an account at risk. Each mod runs in its own JavaScript engine,
and:

- has no network access, and no access to Discord's memory, messages or account. The only setting of the account it can
  read or change is the one of `phoenix.activity`, the only thing it can keep from being sent is the typing notice, and
  the only thing it can change in what is sent is how a message that is too long is cut. The
  only action it can do for the user is `phoenix.servers.markAllRead`, during a click;
- can only read files in its own folder, through `import` and `rain`;
- is limited to 64 MB of memory;
- is stopped if it blocks for more than 2 seconds. Split long work with `setTimeout`;
- is not kept if it throws an error while starting.

If you need something that the API does not offer, open an issue that describes the mod you want to make.
