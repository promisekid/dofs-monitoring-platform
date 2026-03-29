import argparse
import csv
import math
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", required=True)
    parser.add_argument("--rows", type=int, default=4096)
    parser.add_argument("--channels", type=int, default=4)
    args = parser.parse_args()

    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)

    with output.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.writer(fh)
        for row in range(args.rows):
            values = []
            for channel in range(args.channels):
                amplitude = 12000 + channel * 3000
                angle = 2.0 * math.pi * ((row + channel * 11) % 200) / 200.0
                value = amplitude * math.sin(angle)
                if channel == 1 and 1200 <= row < 1400:
                    value = 31000
                if channel == 2 and 2600 <= row < 2800:
                    value += 15000 * math.sin(angle * 6.0)
                value = max(-32768, min(32767, int(value)))
                values.append(value)
            writer.writerow(values)

    print(f"generated csv: {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
