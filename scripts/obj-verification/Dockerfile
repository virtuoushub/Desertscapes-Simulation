FROM mcr.microsoft.com/playwright:v1.66.1-noble@sha256:6e51ecafc37cbc4a35e851b5610767561f89e7f0de7d2e91032b74a24f854199

RUN apt-get update \
    && apt-get install -y --no-install-recommends blender g++ \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/obj-verification
COPY package.json package-lock.json ./
RUN npm ci --ignore-scripts --no-audit --no-fund
COPY browser.cjs blender.py geometry.py transverse.cpp run.sh ./

WORKDIR /evidence
ENTRYPOINT ["bash", "/opt/obj-verification/run.sh"]
