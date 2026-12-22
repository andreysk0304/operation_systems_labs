FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev strace \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /work
ENTRYPOINT ["sh", "lab1/trace.sh"]
