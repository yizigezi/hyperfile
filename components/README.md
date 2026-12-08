# HyperFile Components

This directory contains independently packaged Falcon MiniApps.

Each component owns its MiniApp manifest, source, native JSAPI modules, build scripts and release workflow. The host app only discovers and installs component AMR packages.

## Component conventions

- `component.json`: stable component identity and compatibility metadata.
- `package.json`: standalone Falcon MiniApp build configuration.
- `src/`: app lifecycle and pages.
- `native/`: component-owned native sources and QuickJS headers.
- `tools/`: reproducible component build scripts.
- Releases use immutable beta tags and include the AMR plus SHA-256 manifest.

Do not load native modules from HyperFile's own package: a component must carry its own native libraries.
