# Mutation testing for lib/rnet and lib/bridge. Usage: docs/agents/mutation-testing.md.
# Mull is a Clang plugin, so this builds the native tests with Clang, without PlatformIO.
FROM ubuntu:24.04

# Keep these two at the versions `pio test -e native` uses (firmware/platformio.ini; Unity comes from PlatformIO).
ARG ARDUINOJSON=7.4.3
ARG UNITY=2.6.1
ARG MULL=0.40.0
ARG MULL_URL=https://github.com/mull-project/mull/releases/download/${MULL}

ADD --checksum=sha256:e4709a457ef536e486f32dcdf4d2b37e6633acad7dd81abd117b0a871107c96a \
    ${MULL_URL}/Mull-${MULL}-ubuntu-amd64-24.04.deb /tmp/
ADD --checksum=sha256:6115be902b4d71c94ebd6199ad81c5aa8b06e1d970e63d6da21a1a2eaa44a6bb \
    ${MULL_URL}/Mull-19-${MULL}-LLVM-19.1.1-ubuntu-amd64-24.04.deb /tmp/
RUN apt-get update \
    && apt-get install -y --no-install-recommends clang-19 git ca-certificates sqlite3 /tmp/Mull-*.deb \
    && rm -rf /tmp/*.deb /var/lib/apt/lists/* \
    && git clone -q --depth 1 -b v${ARDUINOJSON} https://github.com/bblanchon/ArduinoJson /opt/ArduinoJson \
    && git clone -q --depth 1 -b v${UNITY} https://github.com/ThrowTheSwitch/Unity /opt/Unity

COPY run.sh /usr/local/bin/mutate
ENTRYPOINT ["bash", "/usr/local/bin/mutate"]
