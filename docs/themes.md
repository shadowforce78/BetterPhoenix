# Themes

BetterPhoenix reads BetterDiscord themes (`.css` files) and applies their **colours** and
their **background picture** to Discord Phoenix.

> Modifying the client is against Discord's Terms of Service. A secondary account is recommended.

Everything is done from Discord's settings, in the **Themes** tab. Changes are applied right away.

## The Themes tab

| Button | What it does |
|---|---|
| **Create a theme** | asks for a name, then opens the editor |
| **Add from a link** | downloads a BetterDiscord theme from its `.css` link. A copied link is already filled in |
| **Add a file** | imports a `.css` file |
| **Open the folder** | opens the `themes` folder |
| **Enable** / **Disable** | one theme at a time: enabling a theme disables the others |
| **Edit** | opens any theme in the editor, downloaded ones included |
| **Delete** | asks first, then moves the theme and its pictures to the recycle bin |

The editor changes the accent, the background, the text, the picture behind Discord and the veil over it. While you choose a
colour, Discord shows it; *Cancel* gives the previous one back. **Reset** goes back to what the theme says.

The editor never changes the theme itself. It writes its settings in one block at the end of the file, between
`/* BetterPhoenix editor: ... */` and `/* BetterPhoenix editor end */`. Deleting the block gives the original theme back.
Importing a newer version of a theme keeps the block.

If Discord changed its button code, the tab only shows the list. The commands and the folder below still work.

## Add a theme by hand

With a link:

```
%LOCALAPPDATA%\BetterPhoenix\BetterPhoenix.exe --theme https://example.com/my.theme.css
```

The link must lead to the file itself. The page of a file on GitHub works too. The command downloads the theme and the
files it imports into one file in the `themes` folder, with its background picture next to it. Discord never downloads
anything for a theme.

With a file: use the same command with its path, or copy it into the `themes` folder yourself. A theme copied by hand
keeps its `@import` lines, which are ignored, and a picture that is only a link is not shown. The command also works on a
file that is already in the folder, and fetches what is missing.

Themes are reloaded on the fly: a modded Discord applies any change to the folder in about a second, without restarting.

- **Disable a theme**: put `_` in front of its name, or delete the file.
- **Several themes**: possible by renaming the files. They are applied in alphabetical order, and the last one wins.
- **Edit a theme**: save the file and Discord follows.

The **Themes** tab also shows how many colours the theme changes and the result of the last reload. `betterphoenix.log` has one `theme applied` line per reload.

## What works

Phoenix has no web page, so there is nothing to apply a style sheet to. BetterPhoenix only reads the *custom
properties* (`--name: value`) that a theme sets on the whole page:

| In the theme | Result |
|---|---|
| Discord's current names, such as `--text-default` or `--background-base-low` | exact |
| Discord's older names, such as `--background-primary` or `--text-normal` | mapped to the closest current colours |
| ClearVision's names, such as `--main-color` or `--background-shading` | mapped to the closest current colours |
| `.theme-dark`, `.theme-light`, `.theme-darker`, `.theme-midnight` | the colours of that Discord theme only |
| `var()`, `calc()`, `rgb()`, `hsl()`, `hsl(from ...)`, `color-mix()` | computed |
| `--background-image: url(...)` | picture behind Discord, see below |
| other pictures, fonts, sizes, positions, animations, hidden elements | ignored |
| rules for a part of the page, such as `.chat { ... }` | ignored |

## Background picture

```css
:root {
    --background-image: url("mountains.jpg");     /* a file of the themes folder: jpg, png, webp, bmp, gif (first image) */
    --background-shading: rgba(0, 0, 0, 0.6);     /* veil over the picture: closer to 1 is darker and easier to read */
}
```

The picture covers the window and keeps its proportions. Only the large surfaces let it through: window, server list,
channels, chat. Menus and dialogs stay opaque. A theme that has a picture but only opaque backgrounds gets a default veil.
`--background-position`, `--background-size`, `--background-filter` and blur are ignored.

`--background-image: none` gives a theme with colours only. That is also what happens when the picture cannot be shown:
missing file, or a version of Discord that is not recognised. `betterphoenix.log` then gives the reason.

Discord's gradient themes (Nitro) compute their own colours and mostly hide a custom theme. The **Themes** tab shows a warning
while one of them is active. Choose one of the four standard themes to see it.

## Write a theme for Phoenix

```css
/**
 * @name My theme
 * @author Me
 * @version 1.0
 */
:root {
    --background-brand: #e64980;            /* Discord's own name: changes this colour only */
    --main-color: #e64980;                  /* changes every colour identical to the accent */
}
.theme-dark {
    --background-base-lowest: #14101a;
    --background-base-lower: #1a1522;
    --background-base-low: #211b2b;
}
```

Discord has 752 colours. Their names are the same as in the web client, where the browser's developer tools show them.
`--main-color`, `--hover-color`, `--success-color` and `--danger-color` are the quickest way to recolour everything
that uses them.

## Limits

Pictures: 24 MB to download, reduced to 2560 pixels on the longest side. 4 MB per file and 32 files. A value that cannot be computed is skipped, and the colour keeps its original value.
