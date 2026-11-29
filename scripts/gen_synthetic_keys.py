#!/usr/bin/env python3
"""Generate a deterministic synthetic raw key file for smoke tests and samples.

These keys are NOT the paper's datasets. They only exercise the pipeline before
the real datasets (address, dblp, url, wiki, ...) are agreed and prepared.

Kinds:
  rands  random printable strings of length 8..32 (like the paper's "rands")
  url    URL-shaped strings sharing a few long prefixes

Example:
    python3 scripts/gen_synthetic_keys.py --kind url --count 200000 --seed 42 \\
        data/raw/synthetic-url.txt
    python3 scripts/prepare_keys.py data/raw/synthetic-url.txt \\
        data/processed/synthetic-url.keys
"""

import argparse
import random
import string
import sys

PRINTABLE = string.ascii_letters + string.digits + "-_./"


def rands(rng: random.Random) -> str:
    return "".join(rng.choice(PRINTABLE) for _ in range(rng.randint(8, 32)))


def url(rng: random.Random) -> str:
    host = rng.choice(["www.example.com", "en.example.org", "news.example.net",
                       "shop.example.com", "docs.example.io"])
    depth = rng.randint(1, 4)
    path = "/".join(
        "".join(rng.choice(string.ascii_lowercase) for _ in range(rng.randint(3, 10)))
        for _ in range(depth))
    tail = f"?id={rng.randrange(10**7)}" if rng.random() < 0.3 else ""
    return f"https://{host}/{path}{tail}"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output")
    parser.add_argument("--kind", choices=["rands", "url"], required=True)
    parser.add_argument("--count", type=int, required=True, help="lines to write")
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()
    rng = random.Random(args.seed)
    make = rands if args.kind == "rands" else url
    with open(args.output, "w", encoding="ascii", newline="\n") as f:
        for _ in range(args.count):
            f.write(make(rng) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
