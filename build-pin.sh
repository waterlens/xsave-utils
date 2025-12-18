#!/usr/bin/env sh

set -e
export SDE_BUILD_KIT=/opt/intel-sde
make -C pin-app
