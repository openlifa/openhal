# openhal

The devices a system and a desktop use: which GPUs, displays, audio endpoints and input devices a
machine has, what each can do, and how one is given to a holder --- an OpenLifa standard.

[![CI](https://github.com/openlifa/openhal/actions/workflows/ci.yml/badge.svg?event=pull_request)](https://github.com/openlifa/openhal/actions/workflows/ci.yml)
[![spec](https://img.shields.io/badge/spec-0.6%20draft-blue)](SPEC.md)
[![code](https://img.shields.io/badge/code-Apache--2.0-green)](LICENSE)
[![text](https://img.shields.io/badge/text-CC%20BY--SA%204.0-lightgrey)](LICENSE-SPEC)

| | |
|---|---|
| [SPEC.md](SPEC.md) | the specification (normative) |
| [src/](src/) | its C++ modules: `openhal`, `openhal.audio`, `openhal.display`, `openhal.cpu` (processors over a connection), `openhal.device` (virtual devices), `openhal.terminal`, `openhal.conformance` and its parts |
| [tests/](tests/) | the conformance checks against implementations that break their clauses |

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
    else
        std::println("could not read: {}", gpus.error().reason);
}
```

openhal is written from two views (SPEC §1.1): the HAL view, a program using a device through an
interface, and the kernel view, the devices a machine gives a kernel and the nodes an environment
is given. Part two is the machine, part three terminals, GPUs and giving a device. The conformance
modules check sources, granters, processors' providers, virtual devices and terminals.

## Implementations

[luban-os/ohal](https://github.com/luban-os/ohal).

## History

The specification was written in openxlings/xlings (`luban/specs/openhal`) and moved here.

## License

The code is Apache-2.0 ([LICENSE](LICENSE)); the specification's text is CC BY-SA 4.0
([LICENSE-SPEC](LICENSE-SPEC)).
