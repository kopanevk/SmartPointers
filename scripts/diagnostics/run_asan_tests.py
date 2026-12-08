"""Run the ASan test binary with a limit on runtime startup or test hangs."""

import platform
import subprocess
import sys


def main(command):
    try:
        result = subprocess.run(command, timeout=30)
    except subprocess.TimeoutExpired:
        print(f"{command[0]}: ASan test run timed out after 30 seconds.", file=sys.stderr)
        if platform.system() == "Darwin":
            print("On macOS 26.4+, try 'brew install llvm@22' and rerun 'make asan'.",
                  file=sys.stderr)
        return 124
    return result.returncode if result.returncode >= 0 else 128 - result.returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
