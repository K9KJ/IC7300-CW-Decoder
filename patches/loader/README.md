# Loader patches

Apply in order to Homebrew 84fb65b457f00bddcf5fb3d044e9f29dad3be48b. scripts/build.sh does this.

| Patch | Problem | Origin |
| --- | --- | --- |
| 01-catalog-index | Menu rows read the wrong flags | Unmodified from [IC7300-ICAP-Port](https://github.com/crisemme/IC7300-ICAP-Port/tree/e4401bec57bdb73e5fc7582e10929b7ee7611682/patches/homebrew/catalog-index) by Cristiano Maranci, IZ0IEN. MIT, see LICENSE.icap. SHA-256 37de4a817a9ac94709fd8955a097211692a0a868e510ab43ed8d104815336a9a |
| 02-cache-order | Missing barrier before an app starts | Project change, same ordering as ICAP v1.0 |
| 03-transmit-key | Full-screen apps hide the TRANSMIT key | Project change. TX status address comes from ICAP v1.0 |
| 04-touch-idle | A no-touch signal read as a held finger, see [the lock-up](../../docs/how-it-works.md#the-lock-up-in-the-first-build) | Project change to the app SDK. |

All four modify Homebrew by jeskko, MIT, see LICENSE.homebrew.
