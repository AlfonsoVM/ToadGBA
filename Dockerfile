# Use pre-built PSP development environment
# SDK fijado a propósito: es el que reproduce la v1.0.43, que funciona en PSP.
# Con v20261203 el emulador compila, pero los juegos no arrancan bien.
# No actualizar sin probar en una PSP real.
FROM pspdev/pspdev:v20261203

# Set PSP development environment variables (should already be set, but just in case)
ENV PSPDEV=/usr/local/pspdev
ENV PATH=$PATH:$PSPDEV/bin
ENV PSPSDK=$PSPDEV/psp/sdk

# Set working directory
WORKDIR /project

# Default command
CMD ["/bin/bash"]