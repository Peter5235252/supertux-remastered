# CA certificate bundle

`cacert.pem` is Mozilla's list of trusted root CAs, as packaged by certifi
(https://github.com/certifi/python-certifi), taken from the PyPI release
`certifi 2026.11.20`. The data is licensed under MPL-2.0.

SHA-256 of `cacert.pem`:
`bb92c6ac31c92f4f553bffd6bf093db02c858c23e111b0b4df9bafa3fdbe00d1`

It is only used on Android (see `setup_tls()` in `src/addon/downloader.cpp`),
where the bundled libcurl (OpenSSL) can't use the system CA directory. Other
platforms ignore it.

To refresh: in an empty directory run `pip download --no-deps certifi`, extract
`certifi/cacert.pem` from the wheel, replace this file, and update the version
and SHA-256 above.
