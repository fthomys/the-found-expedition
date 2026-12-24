# Updates

`runtime/launcher/update.c` asks GitHub at every start, in the background, and only in a
package: `tools/package.py` puts a `version.txt` beside the program, and on Android it is
the app's version. The setting
`updates` holds the channel.

| Channel | Release on GitHub |
|---|---|
| Nightly | the pre-release `nightly`, made anew with every push to `main`. Where a nightly starts |
| Stable | the latest release. Where a tag `v*` without a hyphen starts |
| Off | nothing is asked. So it is when [RecompLauncher](recomplauncher.md) started the program |

The notes of each release end with a line the CI writes,
`<!-- build sha=abc1234 time=1766248061 version=... -->`. Newer is what was committed
later than this program, so changing the channel never goes back to an older version.
The file is checked against the sha256 that GitHub names. Without `curl`, which every
system has (on Android `HttpURLConnection` in its place), or without a connection nothing is offered, and the log says why.

| Package | How it is replaced |
|---|---|
| Windows installer | the new one runs silently over the same folder (`/RELAUNCH=1`) and starts the launcher again |
| Linux AppImage | the file changes places with the new one |
| Linux tar.gz | the folder changes places with the new one |
| macOS app | the app out of the DMG changes places with the old one |
| Android | the browser fetches the APK, and Android asks whether to install it |
| Windows zip, or a place that cannot be written to | the launcher opens the release's page instead |

The new version gets the folders of the old one through `FE_USER_DIR` and
`FE_LAUNCHER_HOME`. If the old one cannot be replaced, it goes back to its place.
Discs are translated again only when that is needed ([game-library.md](../architecture/game-library.md#when-a-disc-is-prepared-again)).

`tools/update_test.py` goes the whole way with a stand-in for GitHub that
`FE_UPDATE_URL` names. The CI runs it with the packages of every system before
they are published.
