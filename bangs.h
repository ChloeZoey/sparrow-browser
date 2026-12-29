/* !bangs: type "!w linux" (or "linux !w") in the address bar to search a site
 * directly, as in DuckDuckGo. The list is part of Sparrow and works offline: no
 * request is made to anyone to look a bang up. Your own go in Settings, General.
 * Included by sparrow.c. */

typedef struct { const char *tag, *name, *url; } Bang;

/* %s is where the search words go. Without words a bang opens the site's front page. */
static const Bang bangs[] = {
    /* search engines, including small-web ones */
    { "g", "Google", "https://www.google.com/search?q=%s" },
    { "gi", "Google Images", "https://www.google.com/search?tbm=isch&q=%s" },
    { "gm", "Google Maps", "https://www.google.com/maps/search/%s" },
    { "gn", "Google News", "https://news.google.com/search?q=%s" },
    { "scholar", "Google Scholar", "https://scholar.google.com/scholar?q=%s" },
    { "b", "Bing", "https://www.bing.com/search?q=%s" },
    { "bi", "Bing Images", "https://www.bing.com/images/search?q=%s" },
    { "y", "Yahoo", "https://search.yahoo.com/search?p=%s" },
    { "ddg", "DuckDuckGo", "https://duckduckgo.com/?q=%s" },
    { "ddgl", "DuckDuckGo Lite", "https://lite.duckduckgo.com/lite/?q=%s" },
    { "brave", "Brave Search", "https://search.brave.com/search?q=%s" },
    { "sp", "Startpage", "https://www.startpage.com/sp/search?query=%s" },
    { "mojeek", "Mojeek", "https://www.mojeek.com/search?q=%s" },
    { "yandex", "Yandex", "https://yandex.com/search/?text=%s" },
    { "ecosia", "Ecosia", "https://www.ecosia.org/search?q=%s" },
    { "kagi", "Kagi", "https://kagi.com/search?q=%s" },
    { "qwant", "Qwant", "https://www.qwant.com/?q=%s" },
    { "wiby", "Wiby (small web)", "https://wiby.me/?q=%s" },
    { "frogfind", "FrogFind (old computers)", "https://frogfind.com/?q=%s" },
    { "marginalia", "Marginalia (small web)", "https://marginalia-search.com/search?query=%s" },
    { "mwmbl", "Mwmbl (community search)", "https://mwmbl.org/?q=%s" },
    { "searchmysite", "Search My Site (personal sites)", "https://searchmysite.net/search/?q=%s" },
    { "teclis", "Teclis (Kagi small web)", "https://teclis.com/?q=%s" },
    /* reference */
    { "w", "Wikipedia", "https://en.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wen", "Wikipedia (English)", "https://en.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wsimple", "Simple English Wikipedia", "https://simple.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wde", "Wikipedia (German)", "https://de.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wfr", "Wikipedia (French)", "https://fr.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wes", "Wikipedia (Spanish)", "https://es.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wit", "Wikipedia (Italian)", "https://it.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wpt", "Wikipedia (Portuguese)", "https://pt.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wnl", "Wikipedia (Dutch)", "https://nl.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wru", "Wikipedia (Russian)", "https://ru.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wja", "Wikipedia (Japanese)", "https://ja.wikipedia.org/wiki/Special:Search?search=%s" },
    { "wikt", "Wiktionary", "https://en.wiktionary.org/wiki/Special:Search?search=%s" },
    { "wc", "Wikimedia Commons", "https://commons.wikimedia.org/w/index.php?search=%s" },
    { "wd", "Wikidata", "https://www.wikidata.org/w/index.php?search=%s" },
    { "wa", "Wolfram Alpha", "https://www.wolframalpha.com/input?i=%s" },
    { "dict", "Dictionary.com", "https://www.dictionary.com/browse/%s" },
    { "thes", "Thesaurus.com", "https://www.thesaurus.com/browse/%s" },
    { "mw", "Merriam-Webster", "https://www.merriam-webster.com/dictionary/%s" },
    { "etym", "Etymology Online", "https://www.etymonline.com/search?q=%s" },
    { "ud", "Urban Dictionary", "https://www.urbandictionary.com/define.php?term=%s" },
    { "tr", "Google Translate", "https://translate.google.com/?sl=auto&tl=en&text=%s&op=translate" },
    { "deepl", "DeepL", "https://www.deepl.com/translator#auto/en/%s" },
    { "arxiv", "arXiv", "https://arxiv.org/search/?query=%s&searchtype=all" },
    { "pubmed", "PubMed", "https://pubmed.ncbi.nlm.nih.gov/?term=%s" },
    { "doi", "DOI", "https://doi.org/%s" },
    { "archive", "Wayback Machine", "https://web.archive.org/web/*/%s" },
    { "gutenberg", "Project Gutenberg", "https://www.gutenberg.org/ebooks/search/?query=%s" },
    { "openlibrary", "Open Library", "https://openlibrary.org/search?q=%s" },
    { "goodreads", "Goodreads", "https://www.goodreads.com/search?q=%s" },
    { "snopes", "Snopes", "https://www.snopes.com/search/%s" },
    /* software and computing */
    { "gh", "GitHub", "https://github.com/search?q=%s" },
    { "gl", "GitLab", "https://gitlab.com/search?search=%s" },
    { "codeberg", "Codeberg", "https://codeberg.org/explore/repos?q=%s" },
    { "so", "Stack Overflow", "https://stackoverflow.com/search?q=%s" },
    { "se", "Stack Exchange", "https://stackexchange.com/search?q=%s" },
    { "su", "Super User", "https://superuser.com/search?q=%s" },
    { "au", "Ask Ubuntu", "https://askubuntu.com/search?q=%s" },
    { "sf", "Server Fault", "https://serverfault.com/search?q=%s" },
    { "mdn", "MDN Web Docs", "https://developer.mozilla.org/en-US/search?q=%s" },
    { "caniuse", "Can I use", "https://caniuse.com/?search=%s" },
    { "npm", "npm", "https://www.npmjs.com/search?q=%s" },
    { "pypi", "PyPI", "https://pypi.org/search/?q=%s" },
    { "crates", "crates.io", "https://crates.io/search?q=%s" },
    { "godoc", "Go packages", "https://pkg.go.dev/search?q=%s" },
    { "dockerhub", "Docker Hub", "https://hub.docker.com/search?q=%s" },
    { "flathub", "Flathub", "https://flathub.org/apps/search?q=%s" },
    { "fdroid", "F-Droid", "https://search.f-droid.org/?q=%s" },
    { "deb", "Debian packages", "https://packages.debian.org/search?keywords=%s" },
    { "man", "Debian manual pages", "https://manpages.debian.org/jump?q=%s" },
    { "ubuntu", "Ubuntu packages", "https://packages.ubuntu.com/search?keywords=%s" },
    { "aur", "Arch User Repository", "https://aur.archlinux.org/packages?K=%s" },
    { "archwiki", "Arch Wiki", "https://wiki.archlinux.org/index.php?search=%s" },
    { "cve", "CVE list", "https://cve.mitre.org/cgi-bin/cvekey.cgi?keyword=%s" },
    { "hn", "Hacker News search", "https://hn.algolia.com/?q=%s" },
    { "lobsters", "Lobsters", "https://lobste.rs/search?q=%s&what=stories" },
    { "whois", "Whois", "https://who.is/whois/%s" },
    { "down", "Is it down?", "https://downforeveryoneorjustme.com/%s" },
    /* video, music, games */
    { "yt", "YouTube", "https://www.youtube.com/results?search_query=%s" },
    { "ytm", "YouTube Music", "https://music.youtube.com/search?q=%s" },
    { "vimeo", "Vimeo", "https://vimeo.com/search?q=%s" },
    { "dm", "Dailymotion", "https://www.dailymotion.com/search/%s" },
    { "twitch", "Twitch", "https://www.twitch.tv/search?term=%s" },
    { "nf", "Netflix", "https://www.netflix.com/search?q=%s" },
    { "imdb", "IMDb", "https://www.imdb.com/find/?q=%s" },
    { "rt", "Rotten Tomatoes", "https://www.rottentomatoes.com/search?search=%s" },
    { "mc", "Metacritic", "https://www.metacritic.com/search/%s/" },
    { "spotify", "Spotify", "https://open.spotify.com/search/%s" },
    { "sc", "SoundCloud", "https://soundcloud.com/search?q=%s" },
    { "bc", "Bandcamp", "https://bandcamp.com/search?q=%s" },
    { "lastfm", "Last.fm", "https://www.last.fm/search?q=%s" },
    { "discogs", "Discogs", "https://www.discogs.com/search/?q=%s" },
    { "genius", "Genius lyrics", "https://genius.com/search?q=%s" },
    { "steam", "Steam", "https://store.steampowered.com/search/?term=%s" },
    { "gog", "GOG", "https://www.gog.com/en/games?query=%s" },
    { "itch", "itch.io", "https://itch.io/search?q=%s" },
    /* shopping */
    { "a", "Amazon", "https://www.amazon.com/s?k=%s" },
    { "amuk", "Amazon UK", "https://www.amazon.co.uk/s?k=%s" },
    { "amde", "Amazon Germany", "https://www.amazon.de/s?k=%s" },
    { "amca", "Amazon Canada", "https://www.amazon.ca/s?k=%s" },
    { "ebay", "eBay", "https://www.ebay.com/sch/i.html?_nkw=%s" },
    { "etsy", "Etsy", "https://www.etsy.com/search?q=%s" },
    { "aliexpress", "AliExpress", "https://www.aliexpress.com/wholesale?SearchText=%s" },
    { "walmart", "Walmart", "https://www.walmart.com/search?q=%s" },
    { "target", "Target", "https://www.target.com/s?searchTerm=%s" },
    { "bestbuy", "Best Buy", "https://www.bestbuy.com/site/searchpage.jsp?st=%s" },
    { "newegg", "Newegg", "https://www.newegg.com/p/pl?d=%s" },
    { "yelp", "Yelp", "https://www.yelp.com/search?find_desc=%s" },
    /* news and social */
    { "bbc", "BBC", "https://www.bbc.co.uk/search?q=%s" },
    { "cnn", "CNN", "https://edition.cnn.com/search?q=%s" },
    { "npr", "NPR", "https://www.npr.org/search?query=%s" },
    { "guardian", "The Guardian", "https://www.theguardian.com/search?q=%s" },
    { "nyt", "New York Times", "https://www.nytimes.com/search?query=%s" },
    { "ap", "AP News", "https://apnews.com/search?q=%s" },
    { "reddit", "Reddit", "https://www.reddit.com/search/?q=%s" },
    { "r", "A subreddit (!r linux)", "https://www.reddit.com/r/%s" },
    { "x", "X (Twitter)", "https://x.com/search?q=%s" },
    { "tw", "X (Twitter)", "https://x.com/search?q=%s" },
    { "fb", "Facebook", "https://www.facebook.com/search/top?q=%s" },
    { "li", "LinkedIn", "https://www.linkedin.com/search/results/all/?keywords=%s" },
    { "pin", "Pinterest", "https://www.pinterest.com/search/pins/?q=%s" },
    { "tumblr", "Tumblr", "https://www.tumblr.com/search/%s" },
    { "quora", "Quora", "https://www.quora.com/search?q=%s" },
    { "medium", "Medium", "https://medium.com/search?q=%s" },
    /* places and weather */
    { "osm", "OpenStreetMap", "https://www.openstreetmap.org/search?query=%s" },
    { "maps", "Google Maps", "https://www.google.com/maps/search/%s" },
    { "wttr", "Weather (wttr.in)", "https://wttr.in/%s" },
    { "stocks", "Yahoo Finance quote", "https://finance.yahoo.com/quote/%s" },
};

static const char *const bang_help[] = { "bangs", "bang", NULL };

/* Takes a "tag url" line apart (in place): the address, or NULL if it cannot work. */
static char *bang_line(char *line, char **tag) {
    line = g_strstrip(line);
    char *sp = strpbrk(line, " \t");
    if (!sp) return NULL;
    *sp = 0;
    char *url = g_strstrip(sp + 1);
    *tag = line[0] == '!' ? line + 1 : line;
    return **tag && g_str_has_prefix(url, "http") && strstr(url, "%s") ? url : NULL;
}

/* The lines the user wrote in Settings. */
static char *custom_bang(const char *tag) {
    gsize n = 0;
    char **lines = g_key_file_get_string_list(B.cfg, "browser", "bangs-custom", &n, NULL);
    char *found = NULL;
    for (gsize i = 0; !found && i < n; i++) {
        char *name = NULL, *url = bang_line(lines[i], &name);
        if (url && g_ascii_strcasecmp(name, tag) == 0) found = g_strdup(url);
    }
    g_strfreev(lines);
    return found;
}

static char *bang_template(const char *tag) {
    char *own = custom_bang(tag);
    if (own) return own;
    for (guint i = 0; i < G_N_ELEMENTS(bangs); i++)
        if (g_str_equal(bangs[i].tag, tag)) return g_strdup(bangs[i].url);
    return NULL;
}

/* Where "!w linux", "linux !w" or "!w" goes, or NULL if this is not a bang
 * Sparrow knows (it is then searched for as typed). */
static char *bang_url(const char *words) {
    if (!cfg_bool("bangs", TRUE) || !strchr(words, '!')) return NULL;
    char *s = g_strstrip(g_strdup(words));
    char *tag = NULL, *query = NULL;
    size_t len = strlen(s);
    if (s[0] == '!' && len > 1) {
        char *sp = strpbrk(s, " \t");
        char *raw = sp ? g_strndup(s + 1, sp - s - 1) : g_strdup(s + 1);
        tag = g_ascii_strdown(raw, -1);
        g_free(raw);
        query = g_strdup(sp ? g_strstrip(sp + 1) : "");
    } else {
        char *sp = strrchr(s, ' ');
        if (sp && sp[1] == '!' && sp[2]) {
            tag = g_ascii_strdown(sp + 2, -1);
            query = g_strstrip(g_strndup(s, sp - s));
        }
    }
    char *out = NULL;
    if (tag) {
        for (int i = 0; bang_help[i]; i++)
            if (g_str_equal(tag, bang_help[i])) out = g_strdup("sparrow:bangs");
        char *tmpl = out ? NULL : bang_template(tag);
        if (tmpl) {
            if (*query) {
                char *q = g_uri_escape_string(query, NULL, FALSE);
                char **parts = g_strsplit(tmpl, "%s", 2);
                out = g_strconcat(parts[0], q, parts[1] ? parts[1] : "", NULL);
                g_strfreev(parts);
                g_free(q);
            } else {                    /* no words: the site's front page */
                const char *slash = strstr(tmpl, "://");
                slash = slash ? strchr(slash + 3, '/') : NULL;
                out = slash ? g_strndup(tmpl, slash - tmpl + 1) : g_strdup(tmpl);
            }
        }
        g_free(tmpl);
    }
    g_free(tag);
    g_free(query);
    g_free(s);
    return out;
}

/* The page behind "!bangs". */
static void bangs_page(GString *s) {
    g_string_append(s,
        "<!doctype html><meta charset=utf-8><title>Search shortcuts</title>"
        "<meta name=viewport content='width=device-width'>"
        "<style>body{font:16px/1.45 sans-serif;max-width:46em;margin:2em auto;padding:0 1em}"
        "table{border-collapse:collapse;width:100%}td,th{text-align:left;padding:.25em .6em .25em 0;"
        "border-bottom:1px solid #8883}th{font-size:.9em;color:#777}code{background:#8882;padding:0 .3em}"
        "@media(prefers-color-scheme:dark){:root{color-scheme:dark}body{background:#1b1d1f;color:#d6d3cd}"
        "a{color:#8ab4f8}th{color:#999}}</style><h1>Search shortcuts (!bangs)</h1>"
        "<p>Type a shortcut and your words in the address bar: <code>!w linux</code> searches "
        "Wikipedia, <code>linux !w</code> does the same, and <code>!w</code> alone opens the "
        "site. The list is inside Sparrow; nothing is looked up online, and the words go only "
        "to the site you chose. Add your own, or switch this off, in Settings, General. "
        "<a href='sparrow:home'>Back to the start page</a></p><table><tr><th>Type<th>Searches");
    char **own = g_key_file_get_string_list(B.cfg, "browser", "bangs-custom", NULL, NULL);
    for (int i = 0; own && own[i]; i++) {
        char *line = g_strstrip(own[i]);
        char *sp = strpbrk(line, " \t");
        if (!sp) continue;
        *sp = 0;
        char *tag = g_markup_escape_text(line[0] == '!' ? line + 1 : line, -1);
        char *url = g_markup_escape_text(g_strstrip(sp + 1), -1);
        g_string_append_printf(s, "<tr><td><code>!%s</code><td>%s <small>(yours)</small>", tag, url);
        g_free(tag);
        g_free(url);
    }
    g_strfreev(own);
    for (guint i = 0; i < G_N_ELEMENTS(bangs); i++)
        g_string_append_printf(s, "<tr><td><code>!%s</code><td>%s", bangs[i].tag, bangs[i].name);
    g_string_append(s, "</table>");
}
