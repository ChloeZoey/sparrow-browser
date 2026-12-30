# Security notes and limits

[Back to the README](../README.md)

## Security notes

Pages run in WebKit's sandbox, invalid certificates are refused, third-party
cookies are blocked, and permission requests (location, notifications and so
on) are denied. WebRTC is off. Only Sparrow itself can read its start page
(your bookmarks). The sandbox needs `bubblewrap` and user namespaces. If pages
never load on your system, `SPARROW_NO_SANDBOX=1 sparrow` turns it off; do not
use that for banking.

What Sparrow cannot do for you:

- Engine security holes are fixed only by your distribution's WebKitGTK
  updates. An out-of-date system is not safe for banking.
- The phishing and malware lists check pages and frames, not every image or
  script, and never contain every bad site.
- The video helper is checked against a checksum published with it. That
  catches a damaged download, not a tampered release.
- Block lists are fetched over HTTPS and are not signed.
- "Update now" checks a new Sparrow against the checksum GitHub gives for it, once as you and again as root, right
  before installing. That catches damaged downloads and files changed on your computer. Releases are not signed: somebody
  who took over the project's GitHub account could publish a harmful version, as with a download by hand.
- The reminder of new versions asks GitHub once a week, which then sees your internet address and that Sparrow is used
  there. It can be turned off (Settings, General).
- Nothing is encrypted on disk beyond file permissions: anyone who can use your
  account can read your cookies and bookmarks.
- This was tested by its author's own QA with hostile test pages. It has had no
  independent security audit.

## Limits

- **Not tested** on antiX, on Debian 12, on 32-bit hardware, on real old
  hardware, or with a real bank or social media login. It uses only engine
  functions available since WebKitGTK 2.40 (Debian 12 / antiX 23).
- Debian 13 has no regular 32-bit PC install. For 32-bit machines use antiX or
  Debian 12.
- The simple view and video playback depend on how sites build their pages. A
  YouTube change can break either one. Playback was tested on a virtual display,
  not on old hardware or with sound.
- No security keys / passkeys, no video calls, no password manager, no
  extensions, no history list.
- Some sites refuse browsers they do not recognise.
- Ad blocking is simpler than uBlock Origin: rules needing scripts or advanced
  selectors are skipped, so some ads get through. YouTube's own video ads cannot be
  blocked by address, so Sparrow treats YouTube separately (see [YouTube ads](video.md#youtube-ads)).
