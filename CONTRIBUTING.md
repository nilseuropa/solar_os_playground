# Contributing

Add or change an application in its own directory under `apps/`. Keep generated
files reproducible and include documentation useful to someone browsing the
repository before installation.

Before opening a pull request, run:

```sh
python3 scripts/build_catalog.py
python3 -m unittest discover -s tests
git diff --check
```

Commit the application source and the regenerated `dist/` files together.
The catalog builder canonicalizes UTF-8 text files to LF when packaging so
generated archives remain identical across Windows, macOS, and Linux; other
assets are preserved byte for byte.
Review scripts as executable code with the privileges of their runtime. LiveScript
entries use `.sc` source. Run `livescript check FILE.sc` and test the script
on SolarOS. For graphical examples, use the display dimensions and stride
reported by the runtime.

See [the manifest reference](docs/manifest.md) for the catalog contract.
