FROM mcr.microsoft.com/playwright:v1.56.1-noble@sha256:f1e7e01021efd65dd1a2c56064be399f3e4de00fd021ac561325f2bfbb2b837a

RUN apt-get update \
    && apt-get install -y --no-install-recommends blender g++ \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/obj-verification
COPY package.json package-lock.json ./
RUN npm ci --ignore-scripts --no-audit --no-fund
COPY browser.cjs blender.py transverse.cpp run.sh ./

WORKDIR /evidence
ENTRYPOINT ["bash", "/opt/obj-verification/run.sh"]
