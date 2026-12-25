let clics = phoenix.storage.get('clics', 0);

phoenix.ui.addServerButton({
    label: `Lâcher les saumons (${clics})`,
    icon: 'ExperimentalConfetti',
    onClick(bouton) {
        clics++;
        phoenix.storage.set('clics', clics);
        bouton.label = `Lâcher les saumons (${clics})`;
        // un gros banc tous les 10 clics
        phoenix.effects.rain({ image: 'saumon.png', count: clics % 10 ? 40 : 150 });
    },
});
