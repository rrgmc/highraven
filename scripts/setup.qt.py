# /// script
# requires-python = ">=3.9"
# dependencies = ["aqtinstall"]
# ///
"""aqt, which downloads Qt, at the version and with the hashes in setup.qt.py.lock.

    uv run --locked --script scripts/setup.qt.py install-qt ...

To raise them: uv lock --upgrade --script scripts/setup.qt.py
"""

import sys

from aqt import main

if __name__ == "__main__":
    sys.exit(main())
