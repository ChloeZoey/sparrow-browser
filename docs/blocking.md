# Blocking ads and dangerous sites

[Back to the README](../README.md)

## Protection from dangerous sites

On by default (Settings, Privacy and security). Sparrow checks addresses against the phishing
and malware host lists of [malware-filter](https://gitlab.com/malware-filter)
(PhishTank, OpenPhish, URLhaus; CC BY-SA 4.0 and CC0), about 18,500 addresses in
under 500 KB, with no measurable memory cost. They are refreshed daily.

A clicked link, typed address or redirect to a listed site gets a warning page,
and nothing is sent to the site. You can go back or open it anyway for the
session. A listed frame inside a page is blocked with a short notice. New
phishing sites appear every hour: this reduces risk, it does not remove it.

## Your own block lists

Settings, Ads and blocking: add a list by web address or file, in ad-block (EasyList
style) or hosts-file format. Switch each on or off, or remove it; "Update block
lists now" refreshes them. Hosts-file entries also get the warning page.
Rules needing scripts or advanced selectors are skipped.

## Block lists stay up to date by themselves

Settings, Ads and blocking: **automatically when the browser is idle** (the default; lists older than
3 days, changeable from 1 day to a month), **every day at a time you choose** (a missed time
is made up at the next quiet moment), or only by the button. It is checked once a minute while
Sparrow runs and works quietly: no progress bar, one small message at the end. It waits while
you type, click, scroll or move the pointer (5 minutes of quiet), download, watch a video or
play audio, and while less than 700 MB of memory is free. A failed attempt is retried after an
hour. The lists are about 5 MB; rebuilding the page rules takes a few seconds of processor time.
The settings show when the lists were last made and when the next update is due.

What an update covers: the ad and tracker rules, the cookie-notice rules (compiled even
when switched off, so switching on is instant), the address-cleaning rules, and **your own
lists** (each is fetched again from its address). The phishing and malware lists follow a
shorter clock of their own, because they go stale within days: checked every hour while
Sparrow runs and downloaded when older than a day (a week in slow-connection mode), also
when automatic list updates are off. If they cannot be downloaded Sparrow says so and
tries again within the hour; the older copy stays in use meanwhile.
