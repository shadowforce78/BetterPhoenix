// Others do not see "... is typing" while you write. One click next to the microphone turns it on and off.
// Red means hidden. Your choice is kept between launches.
// The idea comes from InvisibleTyping, a BetterDiscord plugin by Strencher. This is a new implementation.

const { storage, typing, ui } = phoenix;

const look = hidden => ({
    label: hidden ? 'Show when I am typing' : 'Hide when I am typing',
    icon: 'Keyboard',
    danger: hidden,
});

if (typing.hidden === null) {
    console.warn('This version of Discord is not supported yet: others still see when you are typing');
} else {
    typing.setHidden(storage.get('hidden', true));

    ui.addAccountButton({
        ...look(typing.hidden),
        onClick(button) {
            typing.setHidden(!typing.hidden);
            button.update(look(typing.hidden));
            storage.set('hidden', typing.hidden);
        },
    });
}
