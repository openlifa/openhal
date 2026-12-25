# openhal

Devices, as a program and as a machine sees them: which there are, what each can do, and how one is given.

A standard of [OpenLifa](https://github.com/openlifa), for GPUs, displays, input, audio, terminals, and the processors and
devices of a virtual machine. The specification, and its interfaces as C++ modules.

[![CI](https://github.com/openlifa/openhal/actions/workflows/ci.yml/badge.svg?event=pull_request)](https://github.com/openlifa/openhal/actions/workflows/ci.yml)
[![spec](https://img.shields.io/badge/spec-0.7%20draft-blue)](SPEC.md)
[![code](https://img.shields.io/badge/code-Apache--2.0-green)](LICENSE)
[![text](https://img.shields.io/badge/text-CC%20BY--SA%204.0-lightgrey)](LICENSE-SPEC)

```toml
[dependencies]
openlifa.openhal = { git = "https://github.com/openlifa/openhal.git", rev = "<commit>" }   # until it is indexed
```

```cpp
import openhal;

template <openhal::Source S>
void show(const S& source) {
    if (auto gpus = source.list(openhal::Kind::Gpu))
        for (const auto& d : *gpus) std::println("{} ({})", d.name, d.id);
    else std::println("could not read: {}", gpus.error().reason);
}
```

| Path | What it holds |
|---|---|
| [SPEC.md](SPEC.md) | the specification (normative): devices a program uses; the machine a kernel boots on; devices given |
| [src/](src/) | the modules: `openhal`, `openhal.audio`, `.display`, `.disk`, `.cpu`, `.gpu`, `.device`, `.terminal`, and `openhal.conformance` |
| [tests/](tests/) | the conformance checks, against implementations that break their clauses |

## What it is not

- Not an implementation: it opens no device. [luban-os/ohal](https://github.com/luban-os/ohal) is one.
- Not a driver's interface: it says what a device can do, not how its registers are written.

## Build and test

```bash
mcpp test
```

## License

The code is [Apache-2.0](LICENSE), the specification's text [CC BY-SA 4.0](LICENSE-SPEC).
