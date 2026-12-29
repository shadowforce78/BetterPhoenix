// Editor autocompletion for mods. In VS Code, add this as the first line of your index.js:
//   /// <reference path="../../phoenix.d.ts" />

interface ServerButton {
    /** Tooltip text, 100 bytes at most (UTF-8). Assign to change it. */
    label: string;
    /** Icon name, see phoenix.ui.icons. Assign to change it. */
    icon: string;
    /** Assign to replace the click handler. */
    set onClick(handler: (button: ServerButton) => void);
    /** Removes the button. It cannot be used afterwards. */
    remove(): void;
}

interface AccountButton {
    /** Read aloud by screen readers. 100 bytes at most (UTF-8). Assign to change it. */
    label: string;
    /** Icon name, see phoenix.ui.icons. Assign to change it. */
    icon: string;
    /** Red, like the microphone button when it is off. Assign to change it. */
    danger: boolean;
    /** Several changes at once, drawn once. */
    update(changes: { label?: string; icon?: string; danger?: boolean }): void;
    /** Assign to replace the click handler. */
    set onClick(handler: (button: AccountButton) => void);
    /** Removes the button. It cannot be used afterwards. */
    remove(): void;
}

/**
 * owner: name of its owner, when Discord knows them. created, joined: dates, written like Windows does. members: all of them.
 * channels: without categories and threads. roles: without @everyone. boosts. language: only when the server chose one other
 * than Discord's default, English.
 */
/** Discord's own names for the permissions of a server. */
type Permission =
    | "CREATE_INSTANT_INVITE"
    | "KICK_MEMBERS"
    | "BAN_MEMBERS"
    | "MANAGE_CHANNELS"
    | "MANAGE_GUILD"
    | "ADD_REACTIONS"
    | "VIEW_AUDIT_LOG"
    | "PRIORITY_SPEAKER"
    | "STREAM"
    | "VIEW_CHANNEL"
    | "SEND_MESSAGES"
    | "SEND_TTS_MESSAGES"
    | "MANAGE_MESSAGES"
    | "EMBED_LINKS"
    | "ATTACH_FILES"
    | "READ_MESSAGE_HISTORY"
    | "MENTION_EVERYONE"
    | "USE_EXTERNAL_EMOJIS"
    | "VIEW_GUILD_INSIGHTS"
    | "CONNECT"
    | "SPEAK"
    | "MUTE_MEMBERS"
    | "DEAFEN_MEMBERS"
    | "MOVE_MEMBERS"
    | "USE_VAD"
    | "CHANGE_NICKNAME"
    | "MANAGE_NICKNAMES"
    | "MANAGE_ROLES"
    | "MANAGE_WEBHOOKS"
    | "MANAGE_GUILD_EXPRESSIONS"
    | "USE_APPLICATION_COMMANDS"
    | "REQUEST_TO_SPEAK"
    | "MANAGE_EVENTS"
    | "MANAGE_THREADS"
    | "CREATE_PUBLIC_THREADS"
    | "CREATE_PRIVATE_THREADS"
    | "USE_EXTERNAL_STICKERS"
    | "SEND_MESSAGES_IN_THREADS"
    | "USE_EMBEDDED_ACTIVITIES"
    | "MODERATE_MEMBERS"
    | "VIEW_CREATOR_MONETIZATION_ANALYTICS"
    | "USE_SOUNDBOARD"
    | "CREATE_GUILD_EXPRESSIONS"
    | "CREATE_EVENTS"
    | "USE_EXTERNAL_SOUNDS"
    | "SEND_VOICE_MESSAGES"
    | "SET_VOICE_CHANNEL_STATUS"
    | "SEND_POLLS"
    | "USE_EXTERNAL_APPS"
    | "PIN_MESSAGES"
    | "BYPASS_SLOWMODE";
type ServerDetail =
    | "owner"
    | "created"
    | "joined"
    | "members"
    | "channels"
    | "roles"
    | "boosts"
    | "language";

interface PanelOptions {
    /** First line, in bold. Cut when it is too long. */
    title?: string;
    /** Second line. Nothing is drawn when it is empty. */
    text?: string;
    /** 5 at most, on the right. */
    buttons?: {
        /** Read aloud by screen readers. 100 bytes at most (UTF-8). */
        label: string;
        /** Defaults to "PuzzlePiece". */
        icon?: string;
        danger?: boolean;
        onClick: (panel: Panel) => void;
    }[];
}

interface Panel {
    readonly title: string;
    readonly text: string;
    readonly buttons: readonly Required<
        NonNullable<PanelOptions["buttons"]>[number]
    >[];
    /** Changes what is given and keeps the rest. */
    update(changes: PanelOptions): void;
    /** Removes the panel. It cannot be used afterwards. */
    remove(): void;
}

/** Something that plays music or a video on this computer, as Windows describes it. */
interface Player {
    /** Windows' name for the program, for example "Spotify.exe". */
    readonly app: string;
    readonly title: string;
    /** For a video, usually the name of the channel. Can be empty. */
    readonly artist: string;
    readonly playing: boolean;
    readonly canToggle: boolean;
    readonly canNext: boolean;
    readonly canPrevious: boolean;
}

declare const phoenix: {
    /** Version of this API. Matches "api" in mod.json. */
    readonly apiVersion: 1;
    /** For example "2.0.102170". */
    readonly discordVersion: string;
    /** The contents of mod.json, plus the mod id (its folder name). */
    readonly mod: {
        readonly id: string;
        readonly name?: string;
        readonly version?: string;
        readonly [key: string]: unknown;
    };
    readonly ui: {
        /** Adds a button at the bottom of the server list. 32 in total, shared by all mods. */
        addServerButton(options: {
            label: string;
            /** Defaults to "PuzzlePiece". */
            icon?: string;
            onClick: (button: ServerButton) => void;
        }): ServerButton;
        /**
         * Adds a button at the bottom left, before the microphone one. 8 in total, shared by all mods.
         * On a Discord version where that row is unknown, the button goes to the server list instead.
         */
        addAccountButton(options: {
            label: string;
            /** Defaults to "PuzzlePiece". */
            icon?: string;
            danger?: boolean;
            onClick: (button: AccountButton) => void;
        }): AccountButton;
        /**
         * Adds a small button above the server list. 4 in total, shared by all mods, two per line.
         * On a Discord version where this is not possible, the button goes to the bottom of the list instead.
         */
        addTopButton(options: {
            label: string;
            /** Defaults to "PuzzlePiece". */
            icon?: string;
            danger?: boolean;
            onClick: (button: AccountButton) => void;
        }): AccountButton;
        /** Whether addPanel works with this version of Discord. */
        readonly hasPanels: boolean;
        /**
         * Adds a line of text with buttons above the microphone, as wide as the card it is in. 3 in total, shared by all mods.
         * Throws when not available.
         */
        addPanel(options: PanelOptions): Panel;
        /** Every Discord icon that can be used by name. Depends on the Discord version. */
        readonly icons: readonly string[];
    };
    readonly effects: {
        /** Makes an image from the mod folder rain over Discord. */
        rain(options: {
            /** Path relative to the mod folder, for example "img/salmon.png". */
            image: string;
            /** 1 to 400, 40 by default. */
            count?: number;
            /** Average length of the longest side in pixels, 8 to 256, 60 by default. */
            size?: number;
        }): void;
    };
    /** The account's "Share my activity" setting: whether others see the game you are playing. */
    readonly activity: {
        /** null: not known yet, or not available for this version of Discord. */
        readonly shared: boolean | null;
        /** Discord saves it, as if its own switch had been used. At most one change per second. Throws when not available. */
        setShared(shared: boolean): void;
        /** Called after every change, also those made in Discord's settings or on another device. Returns a function that stops it. */
        onChange(handler: (shared: boolean | null) => void): () => void;
    };
    readonly servers: {
        /**
         * Marks every server as read, like Discord's own menu does for one. Private messages are left alone. It cannot be undone:
         * it only works in an onClick handler, before any await, and at most once every 5 seconds.
         * Gives how many channels and events were unread.
         */
        markAllRead(): Promise<number>;
        /** Whether setDetails works with this version of Discord. */
        readonly hasDetails: boolean;
        /**
         * Lines to add to the tooltip of every server, under what Discord shows. Each call replaces the lines of this mod;
         * an empty list removes them. BetterPhoenix writes the values itself: the mod does not see them.
         * A line is left out when Discord does not have its value, or when there is nothing to say (no boost).
         * At most 10 lines. Throws when not available.
         */
        setDetails(lines: { show: ServerDetail; text?: string }[]): void;
        /** Whether setPermissionsMenu works with this version of Discord. */
        readonly hasPermissionsMenu: boolean;
        /**
         * Adds the permissions of a member to the menu of a right click on them: what they may do on the server, one menu per
         * group, and the same for each of their roles. The menu of a channel, a category or a thread gets it too, with each role or
         * member it changes the permissions for. BetterPhoenix reads all this itself: the mod gives the texts and does not see
         * who or what was clicked. Null removes it.
         * Each text is 60 bytes at most. Throws when not available, or when another mod already has it.
         */
        setPermissionsMenu(
            menu: {
                /** The groups, in order. A permission that is in no group is never shown. ADMINISTRATOR has its own text. */
                groups: {
                    label: string;
                    permissions: { [name in Permission]?: string };
                }[];
                label?: string;
                /** Instead of the groups, for those who can do everything. */
                owner?: string;
                administrator?: string;
                /** When Discord has not loaded that member. Also the name of someone it does not know, on a channel. */
                unknown?: string;
                /** When nothing is allowed. */
                none?: string;
                /** Opens the list of the roles. */
                roles?: string;
                /** On a channel, in front of each permission it allows or denies. */
                allowed?: string;
                denied?: string;
                /** On a channel that changes nothing. */
                same?: string;
            } | null,
        ): void;
    };
    /** Music and videos that play on this computer, in any program that tells Windows about them: Spotify, browsers... */
    readonly media: {
        readonly available: boolean;
        /** Empty until Windows has answered for the first time: use onChange too. */
        readonly players: Player[];
        /** Called each time something changes: another track, pause... Returns a function that stops it. */
        onChange(handler: (players: Player[]) => void): () => void;
        /** Pauses, or plays again. Like the two others, does nothing when the player is gone or does not allow it. */
        toggle(player: Player): void;
        next(player: Player): void;
        previous(player: Player): void;
    };
    /** "X is typing...", as the others see it. */
    readonly typing: {
        /** Whether this mod hides it. null: not available for this version of Discord. */
        readonly hidden: boolean | null;
        /** Applies to every conversation, until the mod is disabled. Not kept between launches. Throws when not available. */
        setHidden(hidden: boolean): void;
    };
    /** Messages that are too long for Discord. */
    readonly messages: {
        /** false: this version of Discord is not supported, and setSplit throws. */
        readonly canSplit: boolean;
        /** What this mod asked for. null: nothing. */
        readonly split: number | null;
        /**
         * Sends a text that is too long in several messages, instead of saying so. One press of Enter sends count of them at most,
         * from 1 to 5. The rest stays in the text box, and each press of Enter then sends one more. null: as without the mod.
         * A long text that is pasted then goes to the text box, up to 40,000 characters, instead of becoming message.txt.
         * When several mods ask for it, the lowest number counts. A mod never sees the text, and cannot send anything itself.
         */
        setSplit(count: number | null): void;
    };
    /** JSON values kept between launches, 1 MB per mod. */
    readonly storage: {
        get<T = unknown>(key: string, fallback?: T): T;
        set(key: string, value: unknown): void;
        delete(key: string): void;
        keys(): string[];
    };
};
