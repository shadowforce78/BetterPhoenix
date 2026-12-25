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
    /** JSON values kept between launches, 1 MB per mod. */
    readonly storage: {
        get<T = unknown>(key: string, fallback?: T): T;
        set(key: string, value: unknown): void;
        delete(key: string): void;
        keys(): string[];
    };
};
