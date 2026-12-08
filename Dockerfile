# Warehouse web UI as one container (used by Render; see render.yaml and README.md).
#
#   docker build -t warehouse-web .
#   docker run -p 8080:8080 -e WAREHOUSE_WEB_PASSWORD=... -e WAREHOUSE_DB_URL=... warehouse-web

# ---- build ----
FROM debian:bookworm-slim AS build
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates cmake g++ make libpq-dev \
 && rm -rf /var/lib/apt/lists/*
# UTF-8, so CMake can unpack dependency archives with non-ASCII file names.
ENV LANG=C.UTF-8
WORKDIR /src
COPY CMakeLists.txt ./
COPY include include
COPY src src
COPY test test
COPY web web
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build --target warehouse_web -j"$(nproc)"

# ---- run ----
FROM debian:bookworm-slim
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates libpq5 \
 && rm -rf /var/lib/apt/lists/* \
 && useradd --system --no-create-home warehouse
COPY --from=build /src/build/warehouse_web /app/warehouse_web
COPY web /app/web
USER warehouse
ENV PORT=8080
EXPOSE 8080
# Listens on all addresses, so WAREHOUSE_WEB_PASSWORD must be set; the server refuses to
# start without it. The port comes from $PORT (Render sets it).
CMD ["/app/warehouse_web", "--host", "0.0.0.0", "--web-dir", "/app/web"]
