# Toolchain for building and testing treenity: GCC 16, CMake 4.4.3, Ninja.
# GCC 16 is needed for `import std` together with -fsanitize=undefined (GCC 15 crashes on it).
FROM gcc:16

# Must match CMAKE_EXPERIMENTAL_CXX_IMPORT_STD in CMakeLists.txt: the gate UUID changes between CMake versions.
ARG CMAKE_VERSION=4.4.3

RUN apt-get update \
    && apt-get install -y --no-install-recommends ninja-build \
    && rm -rf /var/lib/apt/lists/* \
    && curl -fsSL "https://github.com/Kitware/CMake/releases/download/v${CMAKE_VERSION}/cmake-${CMAKE_VERSION}-linux-x86_64.tar.gz" \
       | tar -xz -C /opt \
    && ln -s /opt/cmake-${CMAKE_VERSION}-linux-x86_64/bin/* /usr/local/bin/
