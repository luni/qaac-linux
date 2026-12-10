FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    cmake \
    file \
    gcc-multilib \
    g++-multilib \
    gdb \
    git \
    ninja-build \
    pkg-config \
    python3 \
    strace \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
