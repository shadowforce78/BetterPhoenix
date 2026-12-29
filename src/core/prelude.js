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
        #id; #label; #icon; #danger; #onClick;
        constructor({ label, icon = 'PuzzlePiece', danger = false, onClick } = {}, place = 0) {
            this.#label = String(label ?? '');
            this.#icon = String(icon);
            this.#danger = Boolean(danger);
            this.#onClick = fn(onClick, 'onClick');
            this.#id = N.addButton(this.#label, this.#icon, place, this.#danger);
            buttons.set(this.#id, this);
        }
        get label() { return this.#label; }
        set label(v) { this.#change(String(v), this.#icon, this.#danger); }
        get icon() { return this.#icon; }
        set icon(v) { this.#change(this.#label, String(v), this.#danger); }
        get danger() { return this.#danger; }
        set danger(v) { this.#change(this.#label, this.#icon, Boolean(v)); }
        /** several changes, drawn once */
        update({ label = this.#label, icon = this.#icon, danger = this.#danger } = {}) {
            this.#change(String(label), String(icon), Boolean(danger));
        }
        set onClick(f) { this.#onClick = fn(f, 'onClick'); }
        #change(label, icon, danger) {
            if (!this.#id) throw new Error('ce bouton a été retiré');
            if (label === this.#label && icon === this.#icon && danger === this.#danger) return;
            N.updateButton(this.#id, label, icon, danger);
            this.#label = label;
            this.#icon = icon;
            this.#danger = danger;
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

    const watchers = new Set();
    const activity = {
        get shared() { return N.activity(); },
        setShared(value) {
            if (typeof value !== 'boolean') throw new TypeError('setShared needs true or false');
            N.setActivity(value);
        },
        onChange(f) { fn(f, 'onChange'); const w = { f }; watchers.add(w); return () => { watchers.delete(w); }; },
    };

    const typing = {
        get hidden() { return N.typing(); },
        setHidden(value) {
            if (typeof value !== 'boolean') throw new TypeError('setHidden needs true or false');
            N.hideTyping(value);
        },
    };

    let waiting = [];
    const servers = {
        markAllRead() {
            return new Promise((resolve, reject) => {
                N.markRead(); // throws when refused
                waiting.push({ resolve, reject });
            });
        },
        get hasDetails() { return N.hasDetails(); },
        setDetails(lines) {
            if (!Array.isArray(lines)) throw new TypeError('setDetails needs a list of { show, text }');
            N.setDetails(lines.flatMap(line => {
                const { show, text = '{}' } = line ?? {}, parts = String(text).split('{}');
                if (parts.length !== 2) throw new TypeError('setDetails: the text needs {} once, where the value goes');
                return [String(show), ...parts];
            }));
        },
    };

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
            addAccountButton: options => new Button(options, 1),
            addTopButton: options => new Button(options, 2),
            icons: Object.freeze(info.icons),
        }),
        effects: Object.freeze({
            rain({ image, count = 40, size = 60 } = {}) { N.rain(String(image ?? ''), count | 0, size | 0); },
        }),
        activity: Object.freeze(activity),
        typing: Object.freeze(typing),
        servers: Object.freeze(servers),
        storage: Object.freeze(storage),
    }));

    return Object.freeze({
        click: id => Button.click(id),
        marked(count) {
            const all = waiting;
            waiting = [];
            for (const w of all)
                if (count === 0xffffffff) w.reject(new Error('Discord did not let us mark the servers as read'));
                else w.resolve(count);
        },
        async activity() {
            const now = N.activity();
            // one failing handler must not stop the others
            await Promise.all([...watchers].map(async w => w.f(now)));
        },
        timer(id) {
            const t = timers.get(id);
            if (!t) return;
            if (t.repeat) N.setTimer(id, t.delay); else timers.delete(id);
            return t.f(...t.args);
        },
    });
})
