// Marks every server as read, with a small button above the server list. Private messages are left alone.
// It cannot be undone, so the first click only turns the button red: click again within 5 seconds to do it.
// The idea comes from ReadAllNotificationsButton, a BetterDiscord plugin by DevilBro. This is a new implementation.

const { servers, ui } = phoenix;

const idle = { label: 'Mark all servers as read', icon: 'DoubleCheckmark', danger: false };
const sure = { label: 'Click again to mark ALL servers as read', icon: 'CircleQuestion', danger: true };

let state = 'idle'; // then 'sure', then 'busy' until the result has been shown: clicks do nothing
let timer = 0;

const button = ui.addTopButton({ ...idle, onClick });

// BetterPhoenix only lets us do it once every 5 seconds: a result stays that long.
function show(next, look, delay) {
    clearTimeout(timer);
    state = next;
    button.update(look);
    if (delay) timer = setTimeout(show, delay, 'idle', idle);
}

async function onClick() {
    if (state === 'busy') return;
    if (state === 'idle') {
        show('sure', sure, 5000);
        return;
    }
    show('busy', idle);
    try {
        const count = await servers.markAllRead();
        console.log(`${count} channels and events marked as read`);
        show('busy', { label: count ? `Marked as read: ${count}` : 'Nothing was unread', icon: 'CheckmarkLarge', danger: false }, 5000);
    } catch (error) {
        console.warn(error.message);
        show('busy', { label: error.message.slice(0, 100), icon: 'Warning', danger: true }, 5000);
    }
}
