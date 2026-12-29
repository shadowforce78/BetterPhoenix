// More about a server when you point at its icon: its owner, its age, its members...
// Remove or move lines below, or change their texts: {} is where the value goes.
// The idea comes from ServerDetails, a BetterDiscord plugin by DevilBro. This is a new implementation.

const { servers } = phoenix;

if (servers.hasDetails) {
    servers.setDetails([
        { show: 'owner', text: 'Owner: {}' },
        { show: 'created', text: 'Created: {}' },
        { show: 'joined', text: 'Joined: {}' },
        { show: 'members', text: 'Members: {}' },
        { show: 'channels', text: 'Channels: {}' },
        { show: 'roles', text: 'Roles: {}' },
        { show: 'boosts', text: 'Boosts: {}' },
        { show: 'language', text: 'Language: {}' },
    ]);
} else {
    console.warn('This version of Discord is not supported yet: tooltips stay as they are');
}
