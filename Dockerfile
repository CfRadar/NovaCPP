# ==========================================
# STAGE 1: VENDOR BUNDLER (Node.js 22)
# ==========================================
FROM node:22-bookworm-slim AS vendor

WORKDIR /app

# Copy package manifests and bundler script BEFORE npm install
# so the package.json "postinstall" hook finds scripts/bundle-vendor.js
COPY package*.json ./
COPY scripts/bundle-vendor.js ./scripts/bundle-vendor.js

# Force devDependencies (esbuild) even if the host sets NODE_ENV=production,
# then emit minified production ESM vendor bundles into render/dist/
RUN npm install --include=dev \
    && NODE_ENV=production node scripts/bundle-vendor.js


# ==========================================
# STAGE 2: C++ BUILD ENVIRONMENT
# ==========================================
FROM debian:bookworm-slim AS builder

ENV DEBIAN_FRONTEND=noninteractive

# Install only the C++17 toolchain, CMake, and OpenSSL headers (no desktop/X11 bloat)
# Optional SQL drivers: add libpq-dev (-DNOVACPP_ENABLE_POSTGRES=ON),
#   libmariadb-dev (-DNOVACPP_ENABLE_MYSQL=ON), or unixodbc-dev (-DNOVACPP_ENABLE_ODBC=ON)
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    libssl-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

# Copy C++ source code and static assets
COPY . .

# Clean any host-copied build/ directory and compile NovaCPP in Release mode
RUN rm -rf build \
    && cmake -B build -DCMAKE_BUILD_TYPE=Release -DNOVACPP_BUILD_TESTS=OFF \
    && cmake --build build --target NovaCPP --parallel


# ==========================================
# STAGE 3: PRODUCTION RUNTIME (HARDENED)
# ==========================================
FROM debian:bookworm-slim AS runner

ENV DEBIAN_FRONTEND=noninteractive \
    ENVIRONMENT=production \
    PORT=8080

# Install only runtime OpenSSL, CA certificates, and curl for healthchecks
RUN apt-get update && apt-get install -y --no-install-recommends \
    libssl3 \
    ca-certificates \
    curl \
    && rm -rf /var/lib/apt/lists/*

# Security: Create unprivileged system user and group
RUN groupadd -g 10001 nova && \
    useradd -u 10001 -g nova -s /bin/false -m nova

WORKDIR /home/nova/app

# Copy compiled Linux binary, static assets, and minified vendor bundles
COPY --from=builder /app/build/NovaCPP ./NovaCPP
COPY --from=builder /app/render ./render
COPY --from=vendor /app/render/dist ./render/dist
COPY --from=builder /app/src/assets ./src/assets

# Pre-create data directory with correct ownership for SQLite WAL volume persistence
RUN mkdir -p /home/nova/app/data && chown -R nova:nova /home/nova/app
VOLUME ["/home/nova/app/data"]

USER nova:nova
EXPOSE 8080

# Forward SIGTERM directly to the process for graceful shutdown
STOPSIGNAL SIGTERM

# Native healthcheck using built-in /healthz probe (respects cloud-injected $PORT)
HEALTHCHECK --interval=15s --timeout=3s --start-period=5s --retries=3 \
  CMD curl -fsS "http://127.0.0.1:${PORT:-8080}/healthz" > /dev/null || exit 1

# Launch the hardened C++ server
CMD ["./NovaCPP"]
