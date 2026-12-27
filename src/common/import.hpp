// What BetterPhoenix.exe --theme does to a theme file before saving it. Portable: the caller downloads.
// Discord never downloads anything for a theme: @import lines are replaced once, here, by the files they name.
#pragma once
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace bp
{
    constexpr size_t kMaxThemeFile = 4 << 20, kMaxPictureFile = 24 << 20;
    constexpr int kMaxImports = 16;

    inline bool https(std::string_view u) { return u.starts_with("https://") && u.size() > 8 && u[8] != '/'; }

    // absolute https address of `ref`, seen from the page `base`; empty if there is none
    inline std::string url_join(const std::string &base, const std::string &ref)
    {
        if (https(ref))
            return ref;
        if (!https(base) || ref.empty() || ref.find(':') < ref.find('/'))
            return "";
        if (ref.starts_with("//"))
            return https("https:" + ref) ? "https:" + ref : "";
        const size_t host = std::min(base.find('/', 8), base.size());
        if (ref[0] == '/')
            return base.substr(0, host) + ref;
        const std::string path = base.substr(0, base.find_first_of("?#"));
        const size_t dir = path.rfind('/');
        return (dir < 8 ? path + "/" : path.substr(0, dir + 1)) + ref;
    }
    // the page of a file on GitHub -> the file itself
    inline std::string raw_url(const std::string &u)
    {
        constexpr std::string_view kGit = "https://github.com/";
        if (!u.starts_with(kGit))
            return u;
        const size_t user = u.find('/', kGit.size()), repo = user == u.npos ? user : u.find('/', user + 1);
        if (repo == u.npos || u.compare(repo, 6, "/blob/"))
            return u;
        return "https://raw.githubusercontent.com/" + u.substr(kGit.size(), repo - kGit.size()) + u.substr(repo + 5);
    }
    // safe name in the themes folder, from an address or a path
    inline std::string theme_file_name(const std::string &from)
    {
        std::string s = from.substr(0, from.starts_with("https://") ? from.find_first_of("?#") : from.npos), r;
        s = s.substr(s.find_last_of("/\\") + 1); // npos + 1 is 0
        for (char c : s)
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')
                r += c;
            else if (!r.empty() && r.back() != '-')
                r += '-';
        r.erase(0, std::min(r.find_first_not_of("._-"), r.size())); // "_" would disable the theme
        if (r.size() > 4 && r.ends_with(".css"))
            r.resize(r.size() - 4);
        r = r.substr(0, 80);
        std::string first = r.substr(0, r.find('.')); // names that Windows reserves, with any extension
        for (char &c : first)
            c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
        const bool device = first == "con" || first == "prn" || first == "aux" || first == "nul" ||
                            (first.size() == 4 && (first.starts_with("com") || first.starts_with("lpt")));
        return (r.empty() || r == "css" ? "theme" : device ? "theme-" + r : r) + ".css";
    }

    // fetch(address, content): false when the download failed; the line is then left as it is
    using Fetch = std::function<bool(const std::string &, std::string &)>;
    inline std::string inline_imports(const std::string &css, const std::string &base, const Fetch &fetch, std::set<std::string> &seen)
    {
        std::string out;
        for (size_t i = 0; i < css.size();)
        {
            if (!css.compare(i, 2, "/*"))
            {
                const size_t e = css.find("*/", i + 2), n = e == css.npos ? css.size() - i : e + 2 - i;
                out.append(css, i, n);
                i += n;
                continue;
            }
            if (css[i] == '{') // @import is only allowed before the first rule
                return out.append(css, i, css.npos);
            size_t e;
            if (css.compare(i, 7, "@import") || (e = css.find(';', i)) == css.npos)
            {
                out += css[i++];
                continue;
            }
            // url(x), url("x") or "x", and nothing after it: a condition such as "print" is not handled
            std::string ref = css.substr(i + 7, e - i - 7);
            auto strip = [&](std::string_view chars)
            {
                const size_t a = ref.find_first_not_of(chars), b = ref.find_last_not_of(chars);
                ref = a == ref.npos ? "" : ref.substr(a, b - a + 1);
            };
            strip(" \t\r\n");
            if (ref.starts_with("url(") && ref.ends_with(")"))
                ref = ref.substr(4, ref.size() - 5);
            strip(" \t\r\n\"'");
            const std::string url = ref.find_first_of(" \t\r\n\"'()") == ref.npos ? url_join(base, ref) : "";
            std::string body;
            if (!url.empty() && seen.contains(url))
                ; // already there
            else if (url.empty() || seen.size() >= (size_t)kMaxImports || !(seen.insert(url), fetch(url, body)))
                out.append(css, i, e + 1 - i);
            else
                out += "/* " + url + " */\n" + inline_imports(body, url, fetch, seen) + "\n";
            i = e + 1;
        }
        return out;
    }
    inline std::string inline_imports(const std::string &css, const std::string &base, const Fetch &fetch)
    {
        std::set<std::string> seen;
        return inline_imports(css, base, fetch, seen);
    }

    // Pictures behind Discord: "--background-image: url(https://...)" becomes "url("name.jpg")" once store(address, name)
    // has put the file next to the theme. The DLL never downloads anything.
    using Store = std::function<bool(const std::string &, std::string &)>;
    inline std::string inline_pictures(const std::string &css, const std::string &base, const Store &store)
    {
        constexpr std::string_view kName = "--background-image";
        std::map<std::string, std::string> done; // address, name; empty when it failed
        std::string out;
        for (size_t i = 0;;)
        {
            const size_t p = css.find(kName, i), a = p == css.npos ? p : css.find_first_not_of(" \t\r\n", p + kName.size());
            if (p == css.npos || a == css.npos)
                return out.append(css, i, css.npos);
            const size_t e = css.find_first_of(";}", a), u = css.find("url(", a);
            size_t from = p + kName.size(), to = from;
            if (css[a] == ':' && e != css.npos && u < e && css.find_first_not_of(" \t\r\n", a + 1) == u)
                if (const size_t z = css.find(')', u); z != css.npos)
                {
                    std::string ref = css.substr(u + 4, z - u - 4);
                    const size_t x = ref.find_first_not_of(" \t\r\n\"'"), y = ref.find_last_not_of(" \t\r\n\"'");
                    ref = x == ref.npos ? "" : ref.substr(x, y - x + 1);
                    // a plain name is a file of the themes folder already, unless the theme comes from the web
                    const std::string url = https(ref) || !base.empty() ? url_join(base, ref) : "";
                    if (!url.empty() && !done.contains(url) && done.size() < 4)
                    {
                        std::string name;
                        done[url] = store(url, name) ? name : "";
                    }
                    if (const auto it = done.find(url); it != done.end() && !it->second.empty())
                        out.append(css, i, u - i), out += "url(\"" + it->second + "\")", i = to = z + 1;
                }
            if (to > i)
                out.append(css, i, to - i), i = to;
        }
    }
    // extension of a picture Windows can decode, from its first bytes; empty if it is something else
    inline std::string picture_type(std::string_view s)
    {
        if (s.starts_with("\xff\xd8\xff"))
            return ".jpg";
        if (s.starts_with("\x89PNG\r\n"))
            return ".png";
        if (s.starts_with("GIF8"))
            return ".gif";
        if (s.starts_with("BM"))
            return ".bmp";
        return s.starts_with("RIFF") && s.size() > 12 && s.substr(8, 4) == "WEBP" ? ".webp" : "";
    }
} // namespace bp
