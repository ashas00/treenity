# TREENITY

## Build and test

`make` and `make test` use a supported local CMake 4.4+ toolchain when one is
available. Otherwise, they automatically use the Docker toolchain defined in
`Dockerfile` (GCC 16, CMake 4.4, and Ninja).

To force the containerized build, run `make docker-all` or `make docker-test`.