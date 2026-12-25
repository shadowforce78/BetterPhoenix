// Execute dans chaque mod avant son code. Construit l'objet « phoenix » au-dessus des fonctions natives (N).
(function (N, info) {
    'use strict';
    const buttons = new Map();
    const timers = new Map();
    const text = v => {
        if (typeof v === 'string') return v;
        if (v instanceof Error) return `${v}\n${v.stack}`;
        try { return JSON.stringify(v) ?? String(v); } catch { return String(v); }
    };
    const logger = level => (...a) => N.log(level, a.map(text).join(' '));
    const fn = (f, what) => {
        if (typeof f !== 'function') throw new TypeError(`${what} doit être une fonction`);
        return f;
    };

    class Button {
        #id; #label; #icon; #onClick;
        constructor({ label, icon = 'PuzzlePiece', onClick } = {}) {
            this.#label = String(label ?? '');
            this.#icon = String(icon);
            this.#onClick = fn(onClick, 'onClick');
            this.#id = N.addButton(this.#label, this.#icon);
            buttons.set(this.#id, this);
        }
        get label() { return this.#label; }
        set label(v) { this.#change(String(v), this.#icon); }
        get icon() { return this.#icon; }
        set icon(v) { this.#change(this.#label, String(v)); }
        set onClick(f) { this.#onClick = fn(f, 'onClick'); }
        #change(label, icon) {
            if (!this.#id) throw new Error('ce bouton a été retiré');
            N.updateButton(this.#id, label, icon);
            this.#label = label;
            this.#icon = icon;
        }
        remove() {
            if (!this.#id) return;
            N.removeButton(this.#id);
            buttons.delete(this.#id);
            this.#id = 0;
        }
        static click(id) { const b = buttons.get(id); if (b) return b.#onClick.call(b, b); }
    }

    let store = null;
    const load = () => store ??= Object.assign(Object.create(null), JSON.parse(N.readStore() || '{}'));
    const storage = {
        get(key, fallback) { const s = load(); return key in s ? structured(s[key]) : fallback; },
        set(key, value) {
            const s = load(), had = key in s, old = s[key];
            const json = JSON.stringify(value);
            if (json === undefined) throw new TypeError('valeur impossible à enregistrer');
            s[key] = JSON.parse(json);
            try { N.writeStore(JSON.stringify(s)); }
            catch (e) { if (had) s[key] = old; else delete s[key]; throw e; }
        },
        delete(key) { const s = load(); if (key in s) { delete s[key]; N.writeStore(JSON.stringify(s)); } },
        keys() { return Object.keys(load()); },
    };
    const structured = v => JSON.parse(JSON.stringify(v));

    let nextTimer = 1;
    const timer = repeat => (f, ms = 0, ...args) => {
        fn(f, 'le rappel');
        const id = nextTimer++, delay = Math.max(repeat ? 10 : 0, Number(ms) || 0);
        timers.set(id, { f, args, repeat, delay });
        N.setTimer(id, delay);
        return id;
    };
    const clear = id => { if (timers.delete(id)) N.clearTimer(id); };

    const define = (name, value) => Object.defineProperty(globalThis, name, { value, enumerable: true });
    define('setTimeout', timer(false));
    define('setInterval', timer(true));
    define('clearTimeout', clear);
    define('clearInterval', clear);
    define('console', Object.freeze({
        log: logger('info'), info: logger('info'), debug: logger('info'), warn: logger('attention'), error: logger('erreur'),
    }));
    define('phoenix', Object.freeze({
        apiVersion: 1,
        discordVersion: info.discord,
        mod: Object.freeze(info.mod),
        ui: Object.freeze({
            addServerButton: options => new Button(options),
            icons: Object.freeze(info.icons),
        }),
        effects: Object.freeze({
            rain({ image, count = 40, size = 60 } = {}) { N.rain(String(image ?? ''), count | 0, size | 0); },
        }),
        storage: Object.freeze(storage),
    }));

    return Object.freeze({
        click: id => Button.click(id),
        timer(id) {
            const t = timers.get(id);
            if (!t) return;
            if (t.repeat) N.setTimer(id, t.delay); else timers.delete(id);
            return t.f(...t.args);
        },
    });
})
