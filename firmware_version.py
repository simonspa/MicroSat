#!/usr/bin/env python3
"""
SPDX-FileCopyrightText: 2024 DESY and the Constellation authors
SPDX-License-Identifier: EUPL-1.2

This script generates a version number from the current git commit-ish at build time
"""

import subprocess

Import("env")

def get_firmware_version():
    ret = subprocess.run(["git", "describe", "--tags"], stdout=subprocess.PIPE, text=True)
    build_version = ret.stdout.strip()
    print ("Firmware Revision: " + build_version)
    return (build_version)

version = get_firmware_version()
env.Append(CPPDEFINES=[("MICROSAT_VERSION", f'\\"{version}\\"')])
