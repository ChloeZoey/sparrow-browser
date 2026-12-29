# Search and light sites

[Back to the README](../README.md)

## Search engines

Chosen under **Settings, General**; privacy-focused engines are listed first.
DuckDuckGo Lite is the default. "Memory" is the whole browser showing one result
page; engines were checked on one day from one network.

| Engine | Memory | Without JavaScript | Notes |
|---|---|---|---|
| DuckDuckGo Lite | 156 MB | yes | plain text results |
| DuckDuckGo HTML | 163 MB | yes | |
| DuckDuckGo No AI | 270 MB | falls back to HTML | AI features off |
| DuckDuckGo, Start, Safe | 280-300 MB | falls back to HTML | Start and Safe looked the same as the main site |
| Startpage | 269 MB | no | |
| Brave Search | 270 MB | yes | |
| Mojeek | 174 MB | no | may ask you to prove you are not a robot |
| Swisscows | 271 MB | yes | shows a paid-plan offer you can cancel |
| MetaGer | 222 MB | - | asks for a paid key before any results |
| Kagi | 237 MB | no | paid service |
| Google | 489 MB | no | |
| Google, web results only | 332 MB | no | may ask you to prove you are not a robot |
| Bing | 281 MB | yes | |
| Yahoo | 329 MB | yes | |
| Ecosia | 313 MB | no | cookie notice |
| Yandex | 319 MB | no | may ask you to prove you are not a robot |
| Wiby | 191 MB | yes | small index of hand-made, old-style sites: few results, no ads |
| FrogFind | 187 MB | yes | made for old computers; Sparrow introduces itself to it as an old browser, because modern browsers get a notice instead of a search box |
| Marginalia | 220 MB | yes | small and independent sites |
| Search My Site | 232 MB | yes | personal sites and blogs their owners submitted |
| Mwmbl | 292 MB | not checked | community-run, open source; refused a plain fetch, so only seen in Sparrow |
| Teclis (Kagi small web) | 370 MB | no | the page is small but its results come from script |

Robot checks seen in testing may have been caused by the test network; where
one appeared, the memory figure is for that page. Qwant is left
out: it answered "temporarily unavailable" every time. DuckDuckGo's `.onion`
address is left out because Sparrow has no Tor support. **Custom address** takes
any URL with `%s` where the words go.

## Search shortcuts (!bangs)

Type `!w linux` (or `linux !w`) in the address bar to search Wikipedia directly, `!yt cats`,
`!gh`, `!so`, `!man`, `!deb`, `!a` and about 120 others (130 in all), as in DuckDuckGo; a bang alone
(`!gh`) opens the site. The list is built into Sparrow, so nothing is looked up online and
it works offline. `!bangs` opens the full list. Your own go in Settings, General (one per
line: `!name https://example.org/search?q=%s`) and win over the built-in ones; Settings says so when a line cannot work. Unknown
bangs are searched for as typed, and the whole feature can be switched off. The list includes
the small-web search engines (Wiby, FrogFind, Marginalia, Teclis, Search My Site, Mwmbl).

## Light web portal

`sparrow:portal`, linked from the start page, lists: light versions of busy sites (CNN
Lite, NPR Text, CBC Lite, ...), about sixty light sites to bookmark (from the lists at
github.com/mdibaiee/awesome-lite-websites and greycoder.com/a-list-of-text-only-new-sites
plus others), and programs to install instead of web apps (mail, office, PDF, music,
news, chat; Debian package names). Every site address was fetched before it was
listed, and 15 that failed or turned out not to be light were left out (see [QA-REPORT.md](../QA-REPORT.md)).
The figures next to each site are the size of its page text and its script count, not
a full measurement. The lists are in `portal/*.tsv`; `tools/check-portal.sh URL` tests
an address again and `tools/make-portal.py > portal.h` rebuilds the page.

**Light versions of busy sites.** Opening CNN, NPR, CBC, the Christian Science Monitor,
YouTube, ESPN, the Guardian, Slashdot or weather.com (their front pages, and CNN and NPR
articles) shows a bar at the top of the page: **Open it**, **Always open it**,
**Not now** (until Sparrow closes) or **Don't ask again**. "Always" sends the site to
its light version before anything of the original is loaded. For YouTube the light
version is Sparrow's own simple view. The answers are kept per site under Settings,
General, where they can be changed, and the offers can be switched off. Some light
versions are not the site's own (marked unofficial), and a light version cannot always
do everything: NPR Text has no audio player, for instance.
