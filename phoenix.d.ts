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
type ServerDetail = "owner" | "created" | "joined" | "members" | "channels" | "roles" | "boosts" | "language";

declare const phoenix: {
    /** Version of this API. Matches "api" in mod.json. */
    readonly apiVersion: 1;
    /** For example "2.0.102170". */
    readonly discordVersion: string;
    /** The contents of mod.json, plus the mod id (its folder name). */
    readonly mod: { readonly id: string; readonly name?: string; readonly version?: string; readonly [key: string]: unknown };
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
    };
    /** "X is typing...", as the others see it. */
    readonly typing: {
        /** Whether this mod hides it. null: not available for this version of Discord. */
        readonly hidden: boolean | null;
        /** Applies to every conversation, until the mod is disabled. Not kept between launches. Throws when not available. */
        setHidden(hidden: boolean): void;
    };
    /** JSON values kept between launches, 1 MB per mod. */
    readonly storage: {
        get<T = unknown>(key: string, fallback?: T): T;
        set(key: string, value: unknown): void;
        delete(key: string): void;
        keys(): string[];
    };
};
