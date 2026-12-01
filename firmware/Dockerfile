# PlatformIO compiler image: toolchain only, project sources are mounted at run time.
FROM python:3.12-slim

# Fixed path: GitHub container jobs override HOME, which would hide ~/.platformio
ENV PLATFORMIO_CORE_DIR=/opt/platformio

RUN pip install --no-cache-dir platformio==6.1.19

WORKDIR /project

COPY platformio.ini ./
RUN pio pkg install && pio pkg install --global --tool platformio/tool-scons
