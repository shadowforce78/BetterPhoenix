// What is playing, above the microphone, with the usual buttons. Everything comes from Windows, like the buttons of its own
// volume panel: no account to connect, and it works with any player that Windows knows.
// The idea comes from SpotifyControls, a BetterDiscord plugin by DevilBro. This is a new implementation.

const FAVOURITE = /spotify/i; // shown first, even when it is paused
const OTHERS = true; // false: never show anything else, such as a video in a browser

const { media, ui } = phoenix;
let panel = null;
let shown = ''; // the player on screen: it stays there when it is paused, unless another one plays

function pick(players) {
    const favourite = players.find(p => FAVOURITE.test(p.app));
    if (favourite || !OTHERS) return favourite;
    return players.find(p => p.playing) ?? players.find(p => p.app === shown);
}

function show(players) {
    const player = pick(players);
    shown = player?.app ?? '';
    if (!player) {
        panel?.remove();
        panel = null;
        return;
    }
    // not SkipBackward and SkipForward: in Discord these mean 10 seconds
    const buttons = [];
    if (player.canPrevious) buttons.push({ label: 'Previous track', icon: 'DoubleChevronSmallLeft', onClick: () => media.previous(player) });
    if (player.canToggle) {
        buttons.push({ label: player.playing ? 'Pause' : 'Play', icon: player.playing ? 'Pause' : 'Play', onClick: () => media.toggle(player) });
    }
    if (player.canNext) buttons.push({ label: 'Next track', icon: 'DoubleChevronSmallRight', onClick: () => media.next(player) });
    const content = { title: player.title, text: player.artist, buttons };
    if (panel) panel.update(content);
    else panel = ui.addPanel(content);
}

if (ui.hasPanels && media.available) {
    media.onChange(show);
    show(media.players);
} else {
    console.warn('This version of Discord is not supported yet: there is no place for the controls');
}
