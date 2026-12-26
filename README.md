# EDN.C

EDN.C is a C11 library for reading and writing [EDN (Extensible Data Notation)](https://github.com/edn-format/edn),
the data format used by Clojure.

[![CI](https://github.com/DotFox/edn.c/workflows/CI/badge.svg)](https://github.com/DotFox/edn.c/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](https://opensource.org/licenses/MIT)

- Read UTF-8 data with a zero-copy reader and custom handlers for tagged literals.
- Process EDN as it arrives and skip unwanted forms with the event reader.
- Write compact or pretty-printed EDN, or emit values incrementally without building a tree.
- Build for Linux, macOS, BSD, Windows and WebAssembly, with SIMD support for x86-64, ARM64 and Wasm.

## Documentation

[Build and install](man/edn_build.7.rst) · [Quick start](man/edn.3.rst#quick-start) · [Examples](examples/) · [Benchmarks](man/edn_build.7.rst#benchmarks)

| Page | Contents |
|------|----------|
| [edn(3)](man/edn.3.rst) | Quick start, ownership, optional features, errors and thread safety |
| [edn_read(3)](man/edn_read.3.rst) | Reading documents, parse options and reusable contexts |
| [edn_reader_create(3)](man/edn_reader_create.3.rst) | Streaming event reader, callbacks and skipping forms |
| [edn_type(3)](man/edn_type.3.rst) | Value types and type predicates |
| [edn_int64_get(3)](man/edn_int64_get.3.rst) | Integers, floats, big numbers, ratios |
| [edn_string_get(3)](man/edn_string_get.3.rst) | Strings, characters, symbols, keywords |
| [edn_vector_get(3)](man/edn_vector_get.3.rst) | Lists, vectors, sets, maps, lookup and equality |
| [edn_reader_register(3)](man/edn_reader_register.3.rst) | Tagged literals and custom readers |
| [edn_external_create(3)](man/edn_external_create.3.rst) | External values created by custom readers |
| [edn_value_meta(3)](man/edn_value_meta.3.rst) | Metadata |
| [edn_write(3)](man/edn_write.3.rst) | Writer |
| [edn_emitter_create(3)](man/edn_emitter_create.3.rst) | Streaming emitter |
| [edn(5)](man/edn.5.rst) | Syntax accepted by the reader, including the optional extensions |

## Contributing

See the [development guide](man/edn_build.7.rst#development) for build and test
instructions and the [source overview](man/edn_build.7.rst#source-overview) for parser internals.

## License

[MIT](LICENSE) © 2025 Kirill Chernyshov

## Acknowledgments

- [EDN specification](https://github.com/edn-format/edn)
- Inspired by Clojure's EDN implementation
- Benchmark files from [fast-edn](https://github.com/tonsky/fast-edn)
- SWAR (SIMD Within A Register) digit parsing technique from [simdjson](https://github.com/simdjson/simdjson)
- Fast double parsing using Clinger's algorithm (William D. Clinger, 1990) - "How to Read Floating Point Numbers Accurately"
- SIMD optimization patterns from high-performance JSON parsers (simdjson, yyjson)
