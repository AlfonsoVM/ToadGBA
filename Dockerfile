# Use pre-built PSP development environment
# Versión fijada (28-12-2026) para que la compilación sea reproducible
FROM pspdev/pspdev:latest@sha256:197b0f4e483ad9d1a24cf43a1656d2bd19ab372666421d181c37d2b5fbb0b945

# Set PSP development environment variables (should already be set, but just in case)
ENV PSPDEV=/usr/local/pspdev
ENV PATH=$PATH:$PSPDEV/bin
ENV PSPSDK=$PSPDEV/psp/sdk

# Set working directory
WORKDIR /project

# Default command
CMD ["/bin/bash"]