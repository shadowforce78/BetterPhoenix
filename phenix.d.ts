// Autocomplétion pour les mods. Dans VS Code, ajoute en haut de ton index.js :
//   /// <reference path="../../phenix.d.ts" />

interface ServerButton {
    /** Texte de l'infobulle, 100 octets au maximum. */
    label: string;
    /** Nom d'icône, voir phenix.ui.icons. */
    icon: string;
    onClick: (button: ServerButton) => void;
    remove(): void;
}

declare const phenix: {
    readonly apiVersion: 1;
    readonly discordVersion: string;
    /** Le contenu de mod.json, plus l'identifiant (le nom du dossier). */
    readonly mod: { id: string; name?: string; version?: string; [key: string]: unknown };
    readonly ui: {
        /** Ajoute un bouton en bas de la barre des serveurs. 32 au total, tous mods confondus. */
        addServerButton(options: { label: string; icon?: string; onClick: (button: ServerButton) => void }): ServerButton;
        /** Toutes les icônes de Discord utilisables par leur nom. */
        readonly icons: readonly string[];
    };
    readonly effects: {
        /** Fait tomber une image du dossier du mod. count : 1 à 400, size : 8 à 256 pixels. */
        rain(options: { image: string; count?: number; size?: number }): void;
    };
    /** Valeurs JSON gardées entre deux lancements, 1 Mo par mod. */
    readonly storage: {
        get<T = unknown>(key: string, fallback?: T): T;
        set(key: string, value: unknown): void;
        delete(key: string): void;
        keys(): string[];
    };
};
