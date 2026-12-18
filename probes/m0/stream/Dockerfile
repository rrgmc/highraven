# M0: Qt's HTTP server with no display. The build stage has the compiler, the last one only what runs.
FROM debian:trixie-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ cmake ninja-build python3-venv ca-certificates libssl-dev libglib2.0-0t64 zlib1g-dev
RUN python3 -m venv /aqt && /aqt/bin/pip install --no-cache-dir aqtinstall \
 && /aqt/bin/aqt install-qt linux desktop 6.10.3 linux_gcc_64 -O /qt \
      --archives qtbase icu -m qthttpserver qtwebsockets
COPY . /src
RUN cmake -S /src -B /out -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/qt/6.10.3/gcc_64 \
 && cmake --build /out

FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends libssl3t64 libglib2.0-0t64 libgssapi-krb5-2 libbrotli1 openssl procps \
 && rm -rf /var/lib/apt/lists/* && useradd -m m0
COPY --from=build /out/m0-stream /out/m0-client /app/
# Only the Qt libraries the two programs need: no Gui, no Widgets.
COPY --from=build /qt/6.10.3/gcc_64/lib/libQt6Core.so.6 /qt/6.10.3/gcc_64/lib/libQt6Network.so.6 \
     /qt/6.10.3/gcc_64/lib/libQt6HttpServer.so.6 /qt/6.10.3/gcc_64/lib/libQt6WebSockets.so.6 \
     /qt/6.10.3/gcc_64/lib/libicui18n.so* /qt/6.10.3/gcc_64/lib/libicuuc.so* /qt/6.10.3/gcc_64/lib/libicudata.so* /app/lib/
COPY --from=build /qt/6.10.3/gcc_64/plugins/tls /app/plugins/tls
ENV LANG=C.UTF-8 LD_LIBRARY_PATH=/app/lib QT_PLUGIN_PATH=/app/plugins
USER m0
ENTRYPOINT ["/app/m0-stream"]
