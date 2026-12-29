// Which release of BetterPhoenix is the newest, from the answer of GitHub. Portable: the caller downloads.
#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace bp
{
    constexpr std::string_view kReleases = "https://api.github.com/repos/shadowforce78/BetterPhoenix/releases?per_page=30";
    constexpr std::string_view kDownloads = "https://github.com/shadowforce78/BetterPhoenix/releases/download/";

    inline bool number(std::string_view s)
    {
        return !s.empty() && s.size() < 9 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
    }
    inline std::string_view next_part(std::string_view &s) // up to the next dot
    {
        const std::string_view part = s.substr(0, s.find('.'));
        s.remove_prefix(std::min(s.size(), part.size() + 1));
        return part;
    }
    // "1.0.0" or "1.0.0-beta.3". A build made without a version is called "dev": it is not one.
    inline bool is_version(std::string_view s)
    {
        std::string_view main = s.substr(0, s.find('-'));
        if (s.empty() || s.size() > 40 || s.back() == '.' || std::count(main.begin(), main.end(), '.') != 2)
            return false;
        while (!main.empty())
            if (!number(next_part(main)))
                return false;
        return s.back() != '-' && std::all_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x80 && (isalnum(c) || c == '.' || c == '-'); });
    }
    // Order of semver.org: 1.0.0-beta.9 < 1.0.0-beta.10 < 1.0.0. Below 0 when a is older than b.
    inline int compare_versions(std::string_view a, std::string_view b)
    {
        const size_t da = std::min(a.find('-'), a.size()), db = std::min(b.find('-'), b.size());
        std::string_view x = a.substr(0, da), y = b.substr(0, db);
        auto compare = [](std::string_view p, std::string_view q)
        {
            const bool np = number(p), nq = number(q);
            if (np && nq)
                return std::stoi(std::string(p)) - std::stoi(std::string(q));
            return np != nq ? (np ? -1 : 1) : p.compare(q);
        };
        while (!x.empty() || !y.empty())
            if (int c = compare(next_part(x), next_part(y)))
                return c;
        x = a.substr(da), y = b.substr(db);
        if (x.empty() || y.empty())
            return (int)x.empty() - (int)y.empty();
        x.remove_prefix(1), y.remove_prefix(1);
        while (!x.empty() && !y.empty())
            if (int c = compare(next_part(x), next_part(y)))
                return c;
        return (int)y.empty() - (int)x.empty();
    }

    struct Release
    {
        std::string version, zip, hash; // two links; empty: nothing found
    };
    // Reads only the links of the files. The text of a release cannot fake one: a quote inside a JSON string has a \ in front.
    inline Release newest_release(std::string_view json)
    {
        Release best;
        const std::string key = "\"browser_download_url\":";
        for (size_t i = 0; (i = json.find(key, i)) != json.npos;)
        {
            i += key.size();
            while (i < json.size() && json[i] == ' ')
                i++;
            if (i >= json.size() || json[i] != '"')
                continue;
            const std::string_view url = json.substr(i + 1, json.find('"', i + 1) - i - 1);
            constexpr std::string_view kName = "/BetterPhoenix-", kEnd = ".zip";
            if (url.size() > 300 || !url.starts_with(kDownloads) || !url.ends_with(kEnd))
                continue;
            std::string_view tag = url.substr(kDownloads.size());
            const size_t slash = tag.find('/');
            if (slash == tag.npos || !tag.substr(slash).starts_with(kName))
                continue;
            const std::string_view version = tag.substr(slash + kName.size(), tag.size() - slash - kName.size() - kEnd.size());
            tag = tag.substr(0, slash);
            if (tag.starts_with('v') || tag.starts_with('V'))
                tag.remove_prefix(1);
            const std::string hash = std::string(url) + ".sha256";
            if (tag != version || version.empty() || !is_version(version) || json.find("\"" + hash + "\"") == json.npos)
                continue; // still being published, or made by hand
            if (best.version.empty() || compare_versions(best.version, version) < 0)
                best = {std::string(version), std::string(url), hash};
        }
        return best;
    }
    // "<64 hexadecimal digits>  <name of the file>"
    inline std::string read_hash(std::string_view s)
    {
        std::string h(s.substr(0, s.find_first_of(" \r\n")));
        for (char &c : h)
            c = (char)tolower((unsigned char)c);
        return h.size() == 64 && h.find_first_not_of("0123456789abcdef") == h.npos ? h : "";
    }
} // namespace bp
