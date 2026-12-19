# SolarOS Playground

Community Python, Lua, LiveScript, and C applications for SolarOS.

Applications live under `apps/`, carry their own `manifest.json`, and are
grouped into the categories declared by `categories.json`. The generated catalogs and `.sopkg` archives are consumed by the native
SolarOS `playground` application.

See [the manifest reference](docs/manifest.md) for the complete field,
capability, and size contract.

## Add an application

1. Copy one of the existing application directories.
2. Choose a unique lowercase `id`.
3. Set `runtime` to `python`, `lua`, `livescript`, or `c`.
4. Put the source and optional assets beside `manifest.json`. For C, include
   `cc.toml` and set `entry` to its generated ELF path.
5. Run:

   ```sh
   python3 scripts/build_catalog.py
   python3 -m unittest discover -s tests
   ```

6. Commit the application source and regenerated `dist/` output.

`.sopkg` files are ordinary deterministic ZIP archives. Downloaded scripts run
with the privileges of their runtime. Review LiveScript contributions as
native code that is compiled on the device. Playground builds C and LiveScript
applications during installation and stores the generated executables on the
device. See the [LiveScript guide](https://github.com/vulcanlogic/solaros-livescript#readme).

## Fix a failing catalog check

GitHub Actions regenerates the catalog and checks that the committed `dist/`
directory matches the current `apps/`, `categories.json`, and retained packages.
If the check reports `dist output is stale`, regenerate the distribution from
the repository root and commit the result to your pull request branch:

```sh
python3 scripts/build_catalog.py
git status
git add dist/
git commit -m "Regenerate catalog distribution"
```

`retained-packages.json` lists previously published archives that must stay
available for devices with a cached catalog. Keep the listed archives in `dist/`
with their original bytes. The catalogs list the current app versions.

## Repository URL

Playground firmware with C support uses:

```text
https://raw.githubusercontent.com/nilseuropa/solar_os_playground/main/dist/catalog-v3.json
```

The generator also writes `dist/catalog-v2.json` for Python, Lua, and
LiveScript, and `dist/catalog.json` for Python and Lua. All three catalogs
reference the same source archives.

Forks can generate the same layout and be selected as an alternative source.
