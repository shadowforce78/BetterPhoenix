# BetterPhoenix

A mod loader for **Discord Phoenix**, the native Rust desktop client. The core is written in C++, mods are written in
JavaScript.

BetterDiscord and Vencord patch the web page inside the Electron client. Phoenix has no web page: its interface is
drawn on the GPU by native code. BetterPhoenix patches that code in memory and gives mods a small, stable API.

> [!WARNING]
> Modifying the client is against Discord's Terms of Service and may get an account banned. BetterPhoenix is not
> affiliated with Discord. Quit the modded Discord before starting a game protected by an anti-cheat.

## Install

Windows 10 or later, 64-bit.

1. Download `BetterPhoenixSetup.exe` from the newest release on the Releases page.
2. Run it and click **Install**. It downloads the latest version from GitHub. That is all: mods are now in Discord every time it starts.
3. In Discord's user settings, the **BetterPhoenix** tab, at the bottom of the list, shows the version. The **Mods** tab below it enables and disables mods. The **Themes** tab creates, downloads, edits, enables and disables themes.

BetterPhoenix is copied to `%LOCALAPPDATA%\BetterPhoenix`, for your account only and without administrator rights.
`BetterPhoenixSetup.exe` can then be deleted. To open the window again, look for BetterPhoenix in the Start menu:

- **Check for updates** looks at the releases on GitHub, betas included, and installs the newest one when you ask for it. The mods that
  come with BetterPhoenix are replaced; yours, your themes and your settings are not, and a disabled mod stays disabled. To change an
  included mod, copy it to a folder with another name first.
- **Open mods folder** is where to put more mods.
- **Uninstall** removes everything, and asks whether to keep your mods, themes and settings.

Nothing on disk is changed in Discord's folder. A small program without a window starts with your Windows session, waits for
Discord, and puts the mods in its memory a few seconds after it opens. An update of Discord does not remove BetterPhoenix. If
the new version is not supported yet, Discord starts without mods and a notification says so.

Once installed, the window asks GitHub for the list of releases when it opens. The program in the background never uses the network.

| Command | What it does |
|---|---|
| `BetterPhoenix.exe` | opens the window |
| `BetterPhoenix.exe --install` | installs the files of the zip that are next to it, without downloading anything |
| `BetterPhoenix.exe --dev` | puts the mods next to it in Discord, until Discord is restarted |
| `BetterPhoenix.exe --watch` | the program in the background |
| `BetterPhoenix.exe --check` | only tells whether the installed Discord version is supported |
| `BetterPhoenix.exe --theme <link or file>` | imports a BetterDiscord theme |

In PowerShell, add `| Out-Host` after a command to wait for its answer.

The executable is not signed, so Windows or an antivirus may show a warning.

## Mods

Each folder in `mods/` is a mod. Enable or disable them in the **Mods** tab of Discord's settings: it applies right away, and
is kept for next time. The tab only puts `_` in front of the name of the folder, which you can also do by hand. Eight mods are included:

- `game-activity-toggle` adds a button next to the microphone that shows or hides the game you are playing. It is red
  while the game is hidden. Inspired by DevilBro's GameActivityToggle for BetterDiscord.
- `invisible-typing` hides "... is typing" from the others while you write. Its button is next to the microphone too, red
  while it hides. Inspired by Strencher's InvisibleTyping for BetterDiscord.
- `music-controls` shows what Spotify is playing above your microphone, with buttons for the previous track, pause and the next
  one. Nothing to connect, and it works with other players too. Inspired by DevilBro's SpotifyControls for BetterDiscord.
- `read-all` adds a small button above the server list that marks every server as read. Click it twice: it cannot be undone. Private
  messages are left alone. Inspired by DevilBro's ReadAllNotificationsButton for BetterDiscord.
- `permissions-viewer` adds *Permissions* to the menu of a right click on a member of a server: what they may do there, and which
  of their roles allows it. On a channel, it shows what is allowed and denied to each role or member. Inspired by Zerebos' PermissionsViewer for BetterDiscord.
- `server-details` adds to the tooltip of a server: its owner, when it was created, when you joined, and how many members, channels,
  roles and boosts it has. Inspired by DevilBro's ServerDetails for BetterDiscord.
- `split-large-messages` sends a message that is too long in several ones, instead of refusing it. One press of Enter sends five at
  most; the rest stays in the text box, and each press of Enter then sends one more. A long text that you paste
  goes to the text box too, instead of becoming a `message.txt` file (up to 40,000 characters). Inspired by DevilBro's SplitLargeMessages for BetterDiscord.
  Several messages in a row can look like spam, to Discord and to others: use it with care.
- `saumons` makes salmon rain over Discord, and is a good example to start from.

To write your own, read **[Writing mods](docs/writing-mods.md)**. The short version:

```js
phoenix.ui.addServerButton({
    label: 'Say hello',
    icon: 'Star',
    onClick() { console.log('Hello!'); },
});
```

## Themes

In Discord's settings, open the **Themes** tab to create your own theme, or to add a BetterDiscord theme from its link.
Themes can be edited, enabled, disabled and deleted there, and Discord changes right away.

For BetterDiscord themes, the colours and the background picture are applied. Phoenix has no web page, so fonts and layout are ignored. See **[Themes](docs/themes.md)**.

## Troubleshooting

Look at `betterphoenix.log`, in `%LOCALAPPDATA%\BetterPhoenix`. It is cleared each time Discord is modded.

- **The version is not supported**: Discord was updated and its code changed too much, so it starts without mods. Look for an update, or
  open an issue with the full output of `BetterPhoenix.exe --check`.
- **The settings tabs are missing**: this version of Discord changed its settings code. Mods still work.
- **A theme does nothing**: `betterphoenix.log` tells how many colours were found in it, and must then say `theme applied`. With a Nitro gradient theme,
  switch to one of the four standard themes.
- **A button is missing**: switch to another server so that Discord redraws the list, then check the log for errors.
- **Discord crashes**: disable your mods one by one to find the cause. Without the **Mods** tab, put `_` in front of the names of their
  folders. When Discord crashes twice in a row right after the mods started, BetterPhoenix stops putting them until you click
  **Start** in its window or restart Windows.

The log is still partly in French.

## Try your changes

```
python tools/build.py --dev
```

This builds what changed, then puts the `mods` folder of the repository in Discord. Nothing is installed: quit Discord completely, open it
again, and it has no mods. Save a file of a mod and it reloads by itself; after a change in the C++ code, run the command again and restart Discord when
it asks for it.

An installed BetterPhoenix is paused, so that it does not put its own mods back. To turn it back on, open its window and click **Start**, or restart Windows.

## Build

You need Python 3.9 or later. Zig is the only other tool, and pip installs it:

```
pip install ziglang
python tools/build.py
```

On Windows, `build.bat` does the same. The
build also works from Linux.

| Command | What it does |
|---|---|
| `python tools/build.py --test` | runs the mod engine and theme tests, without Discord |
| `python tools/build.py --dev` | puts the mods of the repository in Discord until it is restarted |
| `python tools/build.py --package 1.0.0` | builds, then creates the files of a release in `dist/` |

Nothing runs on GitHub when you push: run the tests locally before you do. To publish a release, create it on GitHub
(**Releases → Draft a new release**) with a tag such as `v1.0.0`, and tick **Set as a pre-release** for a beta. Once it
is published, GitHub Actions tests and builds that tag, then attaches the zip and its SHA-256 to the release.

## How it works

See **[Internals](docs/internals.md)** for the reverse engineering method, the patches, and what to do when a Discord
update breaks something.

## Licences

BetterPhoenix is under the [MIT licence](LICENSE). It embeds [QuickJS-ng](https://github.com/quickjs-ng/quickjs), also under the MIT licence
(`third_party/quickjs/LICENSE`).
