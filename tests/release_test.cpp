// The choice of an update. Portable.
#include "../src/common/release.hpp"
#include <cstdio>

int g_bad = 0;
#define CHECK(x) ((x) ? (void)0 : (void)(printf("%s:%d: %s\n", __FILE__, __LINE__, #x), g_bad++))

int main()
{
    using namespace bp;
    const char *order[] = {"0.9.9", "1.0.0-alpha", "1.0.0-beta.2", "1.0.0-beta.3", "1.0.0-beta.3.1", "1.0.0-beta.10", "1.0.0-rc.1", "1.0.0", "1.0.1-beta.1", "1.0.1", "1.0.10", "1.2.0", "10.0.0"};
    for (size_t i = 0; i < std::size(order); i++)
        for (size_t j = 0; j < std::size(order); j++)
        {
            const int c = compare_versions(order[i], order[j]);
            CHECK((c < 0) == (i < j) && (c > 0) == (i > j));
            CHECK(is_version(order[i]));
        }
    for (const char *bad : {"dev", "dev-00194d1", "1.0", "1.0.0.0", "1..0", "1.0.0-", "1.0.0.", "1.0.x", "-1.0.0", "1.0.0-a/b", "1.0.0-\xc3\xa9", "99999999999.0.0"})
        CHECK(!is_version(bad));

    const std::string d(kDownloads);
    auto file = [](const std::string &u) { return "{\"browser_download_url\":\"" + u + "\"},"; };
    auto both = [&](const std::string &tag, const std::string &v)
    { return file(d + tag + "/BetterPhoenix-" + v + ".zip") + file(d + tag + "/BetterPhoenix-" + v + ".zip.sha256"); };
    CHECK(newest_release("").version.empty() && newest_release("{\"message\":\"rate limit\"}").version.empty());
    Release r = newest_release(both("v1.0.0-beta.9", "1.0.0-beta.9") + both("v1.0.0-beta.10", "1.0.0-beta.10") + both("V1.0.0-beta.1", "dev-00194d1"));
    CHECK(r.version == "1.0.0-beta.10" && r.zip == d + "v1.0.0-beta.10/BetterPhoenix-1.0.0-beta.10.zip" && r.hash == r.zip + ".sha256");
    CHECK(newest_release("{\"browser_download_url\": \"" + r.zip + "\", \"browser_download_url\": \"" + r.hash + "\"}").version == "1.0.0-beta.10");
    CHECK(newest_release(file(r.zip)).version.empty());                            // no hash yet
    CHECK(newest_release(both("v1.0.0", "2.0.0")).version.empty());                // the name does not match the tag
    CHECK(newest_release(file("https://evil.example/v9.0.0/BetterPhoenix-9.0.0.zip") + file("https://evil.example/v9.0.0/BetterPhoenix-9.0.0.zip.sha256")).version.empty());
    std::string text = both("v9.0.0", "9.0.0"), body; // links written in the text of a release
    for (char c : text)
        body += c == '"' ? std::string("\\\"") : std::string(1, c);
    CHECK(newest_release("{\"body\":\"" + body + "\"}").version.empty());
    CHECK(newest_release("\"browser_download_url\":").version.empty() && newest_release("\"browser_download_url\":\"" + d).version.empty());

    const std::string h(64, 'a');
    CHECK(read_hash(std::string(64, 'A') + "  x.zip\n") == h && read_hash(h) == h && read_hash(h + "0").empty() && read_hash("<html>").empty() && read_hash("").empty());
    puts(g_bad ? "release_test: ECHEC" : "release_test: OK");
    return g_bad != 0;
}
