#!/usr/bin/env bash
set -euo pipefail

apt-get -o APT::Update::Error-Mode=any update
DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends openssh-server
rm -rf -- /var/lib/apt/lists/*
