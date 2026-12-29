# Stage 1: compile TAO for Linux. Slow, but Docker reuses it until this stage changes.
FROM debian:trixie-slim AS tao
RUN apt-get update && apt-get install -y --no-install-recommends g++ make perl bzip2 \
    && rm -rf /var/lib/apt/lists/*
ADD --checksum=sha256:803747be9aecc45f0530a5beff8617a6afff7e48e1c9f59a127a2fc3869c8528 \
    https://github.com/DOCGroup/ACE_TAO/releases/download/ACE%2BTAO-8_0_8/ACE%2BTAO-src-8.0.8.tar.bz2 /tmp/tao.tar.bz2
RUN mkdir /opt/tao && tar xjf /tmp/tao.tar.bz2 -C /opt/tao --strip-components=1 && rm /tmp/tao.tar.bz2
ENV ACE_ROOT=/opt/tao TAO_ROOT=/opt/tao/TAO MPC_ROOT=/opt/tao/MPC LD_LIBRARY_PATH=/opt/tao/lib
WORKDIR /opt/tao/TAO
COPY docker/lab-linux.mwc lab.mwc
RUN echo '#include "ace/config-linux.h"' > $ACE_ROOT/ace/config.h \
    && printf 'debug = 0\noptimize = 1\nOCFLAGS = -O1\ninclude $(ACE_ROOT)/include/makeinclude/platform_linux.GNU\n' \
       > $ACE_ROOT/include/makeinclude/platform_macros.GNU \
    && perl $ACE_ROOT/bin/mwc.pl -type gnuace lab.mwc
# 4 at a time, so the compiler doesn't run Docker's VM out of memory
RUN make -j4 Naming_Service

# Stage 2: compile the sample against it.
FROM tao AS build
WORKDIR /src
COPY . .
RUN make -j4 TAO_HOME=/opt/tao CXX=g++
# Collect the TAO libraries the server uses. TAO's lib folder holds links, so
# cp -L is needed to get the real files.
RUN mkdir /runtime-libs \
    && ldd bin/inventory_server | awk '$3 ~ "^/opt/tao/" {print $3}' | xargs -I{} cp -L {} /runtime-libs/

# Stage 3: just what the inventory server needs to run.
FROM debian:trixie-slim AS inventory
COPY --from=build /runtime-libs/ /opt/tao/lib/
COPY --from=build /src/bin/inventory_server /usr/local/bin/
RUN echo /opt/tao/lib > /etc/ld.so.conf.d/tao.conf && ldconfig
# Fail the build now, not in the pod, if a library is missing.
RUN ! ldd /usr/local/bin/inventory_server | grep "not found"
USER 10001
ENTRYPOINT ["inventory_server"]
