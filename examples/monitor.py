"""Monitor the primary input for 30 seconds without opening an output."""
from jp_pwned.cli import main

if __name__ == "__main__":
    raise SystemExit(main(["monitor", "--seconds", "30", "--captured-preset-labels"]))
