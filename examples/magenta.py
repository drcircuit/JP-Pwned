"""Opt-in three-second color trial. Close other controller output clients first."""
import time
from jp_pwned import JP1


def main():
    with JP1() as controller:
        print("Preset read. Changing the currently selected bank to magenta.")
        controller.set_colors([0xFF00FF] * 16)
        time.sleep(3)
    print("Session closed; original colors restored unless an error was raised.")


if __name__ == "__main__":  # Required for subprocess spawning on Windows.
    main()
