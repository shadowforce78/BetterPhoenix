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

    const panels = new Map(); // by id: the buttons of a panel have the numbers that follow it
    class Panel {
        #id = 0; #title; #text; #buttons; #look;
        constructor({ title = '', text = '', buttons = [] } = {}) { this.#set(title, text, buttons); }
        #set(title, text, buttons) {
            title = String(title);
            text = String(text);
            buttons = Array.from(buttons, ({ label = '', icon = 'PuzzlePiece', danger = false, onClick } = {}) =>
                Object.freeze({ label: String(label), icon: String(icon), danger: Boolean(danger), onClick: fn(onClick, 'onClick') }));
            const look = JSON.stringify([title, text, buttons]);
            if (look !== this.#look) {
                this.#id = N.setPanel(this.#id, title, text, buttons.flatMap(b => [b.label, b.icon, b.danger]));
                panels.set(this.#id, this);
            }
            this.#look = look;
            this.#title = title;
            this.#text = text;
            this.#buttons = Object.freeze(buttons);
        }
        get title() { return this.#title; }
        get text() { return this.#text; }
        get buttons() { return this.#buttons; }
        /** what is not given does not change; drawn once, and only if something looks different */
        update({ title = this.#title, text = this.#text, buttons = this.#buttons } = {}) {
            if (!this.#id) throw new Error('this panel was removed');
            this.#set(title, text, buttons);
        }
        remove() {
            if (!this.#id) return;
            N.removePanel(this.#id);
            panels.delete(this.#id);
            this.#id = 0;
        }
        static click(id) {
            for (const p of panels.values()) {
                const b = id > p.#id ? p.#buttons[id - p.#id - 1] : undefined;
                if (b) return b.onClick.call(p, p);
            }
        }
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

    const listeners = new Set();
    const command = what => player => N.media(String(player?.app ?? player), what);
    const media = {
        get available() { return N.players() !== null; },
        get players() {
            const flat = N.players() ?? [], all = [];
            for (let i = 0; i < flat.length; i += 7) {
                const [app, title, artist, playing, canToggle, canNext, canPrevious] = flat.slice(i, i + 7);
                all.push(Object.freeze({ app, title, artist, playing, canToggle, canNext, canPrevious }));
            }
            return all;
        },
        onChange(f) {
            fn(f, 'onChange');
            N.players(); // starts watching
            const w = { f };
            listeners.add(w);
            return () => { listeners.delete(w); };
        },
        toggle: command(0),
        next: command(1),
        previous: command(2),
    };

    const typing = {
        get hidden() { return N.typing(); },
        setHidden(value) {
            if (typeof value !== 'boolean') throw new TypeError('setHidden needs true or false');
            N.hideTyping(value);
        },
    };

    const messages = {
        get canSplit() { return N.split() !== null; },
        get split() { return N.split() || null; },
        setSplit(count) {
            if (count !== null && (!Number.isInteger(count) || count < 1)) throw new TypeError('setSplit needs a whole number, or null');
            N.setSplit(count ?? 0);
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
        get hasPermissionsMenu() { return N.hasPermissions(); },
        setPermissionsMenu(menu) {
            if (menu === null) return N.setPermissions(null);
            if (typeof menu !== 'object' || !Array.isArray(menu.groups)) throw new TypeError('setPermissionsMenu needs { groups: [{ label, permissions }] }, or null');
            const texts = { label: 'Permissions', owner: 'Owner: everything', administrator: 'Administrator: everything', unknown: 'Not known', none: 'Nothing', roles: 'Roles',
                allowed: '\u2713', denied: '\u2715', same: 'Same as the server' };
            N.setPermissions([
                ...Object.keys(texts).map(k => String(menu[k] ?? texts[k])),
                ...menu.groups.flatMap(({ label, permissions }) => {
                    const all = Object.entries(permissions);
                    return [String(label), String(all.length), ...all.flat().map(String)];
                }),
            ]);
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
            get hasPanels() { return N.hasPanels(); },
            addPanel: options => new Panel(options),
            icons: Object.freeze(info.icons),
        }),
        effects: Object.freeze({
            rain({ image, count = 40, size = 60 } = {}) { N.rain(String(image ?? ''), count | 0, size | 0); },
        }),
        activity: Object.freeze(activity),
        media: Object.freeze(media),
        typing: Object.freeze(typing),
        messages: Object.freeze(messages),
        servers: Object.freeze(servers),
        storage: Object.freeze(storage),
    }));

    return Object.freeze({
        click: id => buttons.has(id) ? Button.click(id) : Panel.click(id),
        async players() {
            const now = media.players;
            await Promise.all([...listeners].map(async w => w.f(now)));
        },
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
