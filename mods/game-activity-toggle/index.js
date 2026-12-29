// Shows or hides the game you are playing, with one click next to the microphone.
// Same setting as "Share my activity" in Discord, so it follows your account on every device.
// The idea comes from GameActivityToggle, a BetterDiscord plugin by DevilBro. This is a new implementation.

const { activity, ui } = phoenix;

const looks = {
    shared: { label: 'Hide my game activity', icon: 'GameController', danger: false },
    hidden: { label: 'Show my game activity', icon: 'GameController', danger: true },
};
const look = shared => (shared === false ? looks.hidden : looks.shared);

const button = ui.addAccountButton({
    ...look(activity.shared),
    onClick() {
        const { shared } = activity;
        if (shared === null) {
            console.warn('Discord has not told us the current setting yet, or this version is not supported');
            return;
        }
        activity.setShared(!shared); // the button changes with the setting, in onChange
    },
});

activity.onChange(shared => button.update(look(shared)));
