#!/usr/bin/env python3
"""Turn a raw one-key-per-line file into the shared benchmark key format.

Output (see benchmarks/README.md): keys separated by '\\n', sorted by byte value,
unique, each nonempty with bytes 1..127. Lines that cannot be represented are
dropped and counted, never silently changed. A JSON sidecar records the counts,
the options, and the SHA-256 of input and output so runs can be matched later.

Example:
    python3 scripts/prepare_keys.py data/raw/url.txt data/processed/url.keys
    python3 scripts/prepare_keys.py data/raw/url.txt data/processed/url-1m.keys \\
        --sample 1000000 --seed 42
"""

import argparse
import hashlib
import json
import random
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("raw", help="input file, one key per line")
    parser.add_argument("output", help="prepared key file to write")
    parser.add_argument("--strip-cr", action="store_true",
                        help="remove one trailing '\\r' per line (Windows line endings)")
    parser.add_argument("--sample", type=int, default=0,
                        help="keep a seeded uniform sample of this many unique keys")
    parser.add_argument("--seed", type=int, default=42, help="seed for --sample")
    args = parser.parse_args()
    if args.sample < 0:
        parser.error("--sample must be nonnegative")

    with open(args.raw, "rb") as f:
        raw = f.read()
    lines = raw.split(b"\n")
    if lines and lines[-1] == b"":
        lines.pop()  # A final newline does not start another key.

    # Without --strip-cr a trailing '\r' (byte 13) is a valid key byte and is kept;
    # count such lines so Windows line endings are noticed.
    ending_in_cr = sum(1 for line in lines if line.endswith(b"\r"))
    dropped_empty = dropped_bytes = 0
    keys = set()
    for line in lines:
        if args.strip_cr and line.endswith(b"\r"):
            line = line[:-1]
        if not line:
            dropped_empty += 1
        elif any(b < 1 or b > 127 for b in line):
            dropped_bytes += 1
        else:
            keys.add(line)
    unique = len(keys)

    ordered = sorted(keys)  # bytes compare by unsigned byte value
    if args.sample:
        if args.sample > len(ordered):
            print(f"error: --sample {args.sample} exceeds {len(ordered)} unique keys",
                  file=sys.stderr)
            return 1
        ordered = sorted(random.Random(args.seed).sample(ordered, args.sample))
    if not ordered:
        print("error: no usable keys", file=sys.stderr)
        return 1

    out = b"\n".join(ordered) + b"\n"
    with open(args.output, "wb") as f:
        f.write(out)

    meta = {
        "input": args.raw,
        "input_sha256": hashlib.sha256(raw).hexdigest(),
        "input_lines": len(lines),
        "dropped_empty": dropped_empty,
        "dropped_unsupported_bytes": dropped_bytes,
        "duplicates_removed": len(lines) - dropped_empty - dropped_bytes - unique,
        "unique_keys": unique,
        "sample": args.sample or None,
        "seed": args.seed if args.sample else None,
        "strip_cr": args.strip_cr,
        "lines_ending_in_cr": ending_in_cr,
        "output_keys": len(ordered),
        "output_sha256": hashlib.sha256(out).hexdigest(),
        "average_key_length": sum(map(len, ordered)) / len(ordered),
    }
    with open(args.output + ".json", "w") as f:
        json.dump(meta, f, indent=2)
        f.write("\n")
    print(json.dumps(meta, indent=2))
    if ending_in_cr and not args.strip_cr:
        print(f"warning: {ending_in_cr} lines end in '\\r'; use --strip-cr if that is "
              "a Windows line ending", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
