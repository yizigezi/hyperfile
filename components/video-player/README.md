# HyperVideoPlayer MiniApp

This folder is a standalone Falcon MiniApp project. It owns its app ID, lifecycle, page, native player JSAPI, QuickJS header and build script.

## Build

Run from this directory:

```sh
npm install
npm run build:native
npm run check
npm run build:prod
```

The native target is X5 ARMv7 hard-float with a glibc 2.23 ceiling. The resulting `libs/libjsapi_player.so` is bundled into this MiniApp's AMR.

## Beta releases

Changes under `components/video-player/**` trigger `.github/workflows/component-video-player.yml`. A successful push build publishes an immutable GitHub Pre-release with:

- `HyperVideoPlayer.amr`
- `release-manifest.json`
- `SHA256SUMS`

Pull requests build and validate the package but do not publish a release.

## Runtime handoff

The player page accepts `path` and optional `name` in its page options. The host-to-MiniApp launch parameter bridge still needs validation against the device's `miniapp_cli` implementation before HyperFile switches its video-opening route to this app.

## Current limitations

This component is independently packaged, but the host-side component manager and remote download/install flow are not yet wired. The component's current page is copied from the host player so the existing host page remains available during migration.

Beta release tags are pinned to the exact workflow build commit (`github.sha`) so the source snapshot matches the uploaded AMR.

The registry index is refreshed automatically after each successful beta release.

Registry publication rebases on the latest branch head before pushing to avoid losing concurrent host-app commits.
