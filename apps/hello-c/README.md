# Hello C

This example builds two C source files with TinyCC and prints a greeting in the
SolarOS shell. It requires an ESP32-S3 with PSRAM and the `cc` compiler.

```text
playground install hello-c
playground run hello-c
```

Playground reads `cc.toml` during installation and builds `build/hello.elf` on
the device. The installed `hello-c` command runs that ELF.
