# Writing mods

A mod is a folder with a `mod.json` file and some JavaScript. You need no build tools, and no knowledge of memory
patching.

## Your first mod

Create `mods/hello/` with two files. The folder name is the mod's id: lowercase letters, digits, `-` and `_`, 40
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
  read or change is the one of `phoenix.activity`;
- can only read files in its own folder, through `import` and `rain`;
- is limited to 64 MB of memory;
- is stopped if it blocks for more than 2 seconds. Split long work with `setTimeout`;
- is not kept if it throws an error while starting.

If you need something that the API does not offer, open an issue that describes the mod you want to make.
