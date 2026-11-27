# Same Ubuntu 22.04 ARM64 toolchain as Sternenfuchs, standalone bootstrap.
FROM ubuntu:22.04@sha256:b8b6ee6aa931ecd9d0d952abc34dc0e5f7c6a30c6bb71b079fe399fde0329c02
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y \
    ca-certificates git curl cmake ninja-build build-essential python3 zip file \
    binutils pkg-config libsdl2-dev libgles2-mesa-dev libegl1-mesa-dev \
    glslang-tools spirv-cross p7zip-full mesa-utils-extra clang-format \
    && rm -rf /var/lib/apt/lists/*
