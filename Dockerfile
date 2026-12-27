# syntax=docker/dockerfile:1

# Build stage: use the distro-provided CMake/Ninja/nlohmann-json package so
# the image build does not need to bootstrap vcpkg.
FROM ubuntu:24.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        ninja-build \
        nlohmann-json3-dev \
        pkg-config \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .

RUN cmake -S . -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    && cmake --build /build --target hwpersonal --parallel "$(nproc)"

# Runtime stage: the collector only needs the standard C++ runtime; procfs,
# sysfs and cgroup files are consumed read-only from the container mounts.
FROM ubuntu:24.04 AS runtime

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        libstdc++6 \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/hwpersonal

COPY --from=builder /build/hwpersonal /usr/local/bin/hwpersonal
COPY config/ ./config/
COPY schema/ ./schema/

# The collector only reads procfs/sysfs/cgroup; root avoids unnecessary
# permission failures for privileged hardware counters such as RAPL. Users can
# override with `docker run --user ...` when running with relaxed mounts.
ENTRYPOINT ["hwpersonal"]
CMD ["--help"]
