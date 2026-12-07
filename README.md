# SolarOS Playground

Community Python, Lua, and LiveScript applications for SolarOS.

Applications live under `apps/`, carry their own `manifest.json`, and are
grouped into the categories declared by `categories.json`. The generated catalogs and `.sopkg` archives are consumed by the native
SolarOS `playground` application.

See [the manifest reference](docs/manifest.md) for the complete field,
capability, and size contract.

## Add an application

1. Copy one of the existing application directories.
2. Choose a unique lowercase `id`.
3. Set `runtime` to `python`, `lua`, or `livescript`.
4. Put the entry script and optional assets beside `manifest.json`.
5. Run:

   ```sh
   python3 scripts/build_catalog.py
   python3 -m unittest discover -s tests
   ```

6. Commit the application source and regenerated `dist/` output.

`.sopkg` files are ordinary deterministic ZIP archives. Downloaded scripts run
with the privileges of their runtime. Review LiveScript contributions as
native code that is compiled on the device. See the [LiveScript guide](https://github.com/nilseuropa/solaros-livescript#readme).

## Fix a failing catalog check

GitHub Actions regenerates the catalog and checks that the committed `dist/`
directory exactly matches the current `apps/` and `categories.json` contents.
If the check reports `dist output is stale`, regenerate the distribution from
the repository root and commit the result to your pull request branch:

```sh
python3 scripts/build_catalog.py
git status
git add dist/
git commit -m "Regenerate catalog distribution"
```

## Repository URL

Playground firmware with LiveScript support uses:

```text
https://raw.githubusercontent.com/nilseuropa/solar_os_playground/main/dist/catalog-v2.json
```

The generator also writes `dist/catalog.json` with the Python and Lua entries
for earlier firmware. Both catalogs use the same archives.

Forks can generate the same layout and be selected as an alternative source.
