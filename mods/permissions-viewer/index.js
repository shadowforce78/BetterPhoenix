// Permissions in the menu of a right click. On a member: what they may do on the server. On a channel: who it changes that for,
// with what it allows and what it denies.
// Rename, move or remove lines below: the menu follows.
// The idea comes from PermissionsViewer, a BetterDiscord plugin by Zerebos. This is a new implementation.

const { servers } = phoenix;

if (servers.hasPermissionsMenu) {
    servers.setPermissionsMenu({
        label: 'Permissions',
        owner: 'Owner: can do everything',
        administrator: 'Administrator: can do everything',
        unknown: 'Not loaded by Discord yet',
        none: 'No permission',
        roles: 'By role',
        // on a channel, in front of what it changes for a role or a member
        allowed: '✓',
        denied: '✕',
        same: 'Same as the server',
        groups: [
            {
                label: 'Moderation',
                permissions: {
                    KICK_MEMBERS: 'Kick Members',
                    BAN_MEMBERS: 'Ban Members',
                    MODERATE_MEMBERS: 'Time Out Members',
                    MANAGE_MESSAGES: 'Manage Messages',
                    MANAGE_THREADS: 'Manage Threads',
                    MANAGE_NICKNAMES: 'Manage Nicknames',
                    MUTE_MEMBERS: 'Mute Members',
                    DEAFEN_MEMBERS: 'Deafen Members',
                    MOVE_MEMBERS: 'Move Members',
                    VIEW_AUDIT_LOG: 'View Audit Log',
                },
            },
            {
                label: 'Server',
                permissions: {
                    MANAGE_GUILD: 'Manage Server',
                    MANAGE_ROLES: 'Manage Roles',
                    MANAGE_CHANNELS: 'Manage Channels',
                    MANAGE_WEBHOOKS: 'Manage Webhooks',
                    MANAGE_GUILD_EXPRESSIONS: 'Manage Expressions',
                    CREATE_GUILD_EXPRESSIONS: 'Create Expressions',
                    MANAGE_EVENTS: 'Manage Events',
                    CREATE_EVENTS: 'Create Events',
                    VIEW_GUILD_INSIGHTS: 'View Server Insights',
                    VIEW_CREATOR_MONETIZATION_ANALYTICS: 'View Monetization Analytics',
                    CREATE_INSTANT_INVITE: 'Create Invite',
                    CHANGE_NICKNAME: 'Change Nickname',
                },
            },
            {
                label: 'Text',
                permissions: {
                    VIEW_CHANNEL: 'View Channels',
                    SEND_MESSAGES: 'Send Messages',
                    SEND_MESSAGES_IN_THREADS: 'Send Messages in Threads',
                    CREATE_PUBLIC_THREADS: 'Create Public Threads',
                    CREATE_PRIVATE_THREADS: 'Create Private Threads',
                    READ_MESSAGE_HISTORY: 'Read Message History',
                    MENTION_EVERYONE: 'Mention Everyone',
                    EMBED_LINKS: 'Embed Links',
                    ATTACH_FILES: 'Attach Files',
                    ADD_REACTIONS: 'Add Reactions',
                    USE_EXTERNAL_EMOJIS: 'Use External Emoji',
                    USE_EXTERNAL_STICKERS: 'Use External Stickers',
                    SEND_VOICE_MESSAGES: 'Send Voice Messages',
                    SEND_TTS_MESSAGES: 'Send Text-to-Speech Messages',
                    SEND_POLLS: 'Create Polls',
                    PIN_MESSAGES: 'Pin Messages',
                    BYPASS_SLOWMODE: 'Bypass Slowmode',
                    USE_APPLICATION_COMMANDS: 'Use Application Commands',
                    USE_EXTERNAL_APPS: 'Use External Apps',
                },
            },
            {
                label: 'Voice',
                permissions: {
                    CONNECT: 'Connect',
                    SPEAK: 'Speak',
                    STREAM: 'Video',
                    USE_VAD: 'Use Voice Activity',
                    USE_SOUNDBOARD: 'Use Soundboard',
                    USE_EXTERNAL_SOUNDS: 'Use External Sounds',
                    USE_EMBEDDED_ACTIVITIES: 'Use Activities',
                    SET_VOICE_CHANNEL_STATUS: 'Set Voice Channel Status',
                    PRIORITY_SPEAKER: 'Priority Speaker',
                    REQUEST_TO_SPEAK: 'Request to Speak',
                },
            },
        ],
    });
} else {
    console.warn('This version of Discord is not supported yet: the menu of the members stays as it is');
}
