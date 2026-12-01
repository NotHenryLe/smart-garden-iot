# Image for the host-side firmware unit tests (pio test -e native), so a
# Windows PC needs no C++ compiler. Built and run by tools/test_native.ps1.
FROM python:3.12-alpine
# Generous retries: the bench network is a phone hotspot.
RUN apk add --no-cache g++ \
 && pip install --no-cache-dir --retries 10 --timeout 60 platformio==6.2.0
WORKDIR /fw
ENTRYPOINT ["pio"]
CMD ["test", "-e", "native"]
