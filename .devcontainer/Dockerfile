# Development container for building the BOINC libraries, client
# and boinccmd on Linux. See devcontainer.json.
FROM mcr.microsoft.com/devcontainers/base:ubuntu-24.04

RUN apt-get update && export DEBIAN_FRONTEND=noninteractive \
    && apt-get install -y --no-install-recommends \
        autoconf automake build-essential libtool m4 pkg-config \
        libcurl4-openssl-dev libfmt-dev libssl-dev zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*
