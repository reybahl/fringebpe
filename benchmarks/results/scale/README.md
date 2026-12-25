# C and Python benchmarks

[Results, conditions and reproduction](../README.md). Native C uses preallocated ID buffers; Python produces fresh lists.

Raw data: [M3 Pro](arm64/) · [AMD EPYC 7763](x86_64/). Both models and all four corpora are included.

Run `make bench-scale` from the repository root. It fetches pinned inputs, runs the Docker suite and writes raw data plus summaries to .scratch/scale/results.
