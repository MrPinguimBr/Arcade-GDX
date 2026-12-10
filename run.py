#!/usr/bin/env python3
"""Runs Arcade GDX from a source checkout: python3 run.py [options] (see README)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from agdx.__main__ import main  # noqa: E402

if __name__ == "__main__":
    sys.exit(main())
