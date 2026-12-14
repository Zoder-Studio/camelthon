# Camelthon Configuration Specification (.cmlcfg)

`.cmlcfg` uses a custom hierarchical indentation-based format without external YAML/JSON dependencies.

## Syntax Format:
```cmlcfg
camelthon:
    version: 0.1.0

compiler:
    enabled: true
    optimization: 0

interpreter:
    enabled: true

format:
    indentation: 4
    tab: false

runtime:
    name: default

permissions:
    system.command: false
    system.command.timeout_ms: 30000
```

## Parsing Rules:
1. Lines ending with `:` define section headers.
2. Indented key-value pairs define settings inside the section: `key: value`.
3. Support values: strings, integers, floats, booleans (`true`/`false`).
4. Support comment lines starting with `#`.

## Permissions Section:
The `permissions` section controls privileged capabilities:
- `system.command` (bool, default `false`): Allow `!command(...)` to run shell
  commands.
- `system.command.timeout_ms` (int, default `30000`): Default command timeout.
  A `timeout_ms:` on the `!command(...)` call overrides this value.
