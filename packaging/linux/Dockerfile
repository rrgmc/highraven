# The collector as a container, from its archive, so that what runs is what was tested. The folder
# with the archive is all that Docker needs to see:
#   docker build -t highraven-collector -f packaging/linux/Dockerfile build/linux-archives
# `task container-linux` does it. docs/install.md, "The collector in a container", says how to use it.
FROM debian:13-slim AS unpacked
ADD highraven-collector-*-linux-x64.tar.gz /opt/
RUN rm /opt/highraven-collector/highraven-collector.service

FROM debian:13-slim
LABEL org.opencontainers.image.source=https://github.com/rrgmc/highraven \
    org.opencontainers.image.licenses=GPL-3.0-only
# OpenSSL and Kerberos are what the archive leaves to the system. The certificates are for GitHub,
# GitLab and ntfy, and the time zones for a TZ other than UTC.
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates libgssapi-krb5-2 libssl3t64 tzdata \
    && rm -rf /var/lib/apt/lists/*
COPY --from=unpacked /opt/highraven-collector /opt/highraven-collector
RUN ln -s /opt/highraven-collector/highraven-collector /usr/local/bin/ \
    && useradd --uid 1000 --home-dir /data --no-create-home highraven \
    && install -d -o highraven -g highraven -m 700 /data

# Everything that it keeps is in the home folder, so that is the volume. Not --data, which would
# change the ports too.
ENV HOME=/data LANG=C.UTF-8
USER highraven
WORKDIR /data
VOLUME /data
EXPOSE 47611/tcp 47610/udp
# Asks /healthz over HTTPS, and checks the certificate by the key in the volume.
HEALTHCHECK --interval=30s --timeout=10s --start-period=60s --start-interval=2s \
    CMD ["highraven-collector", "status"]
ENTRYPOINT ["highraven-collector"]
CMD ["run"]
