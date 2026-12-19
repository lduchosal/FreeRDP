# FreeRDP for macOS with Kerberos and smartcard logon

`WITH_KRB5` is off by default on Apple platforms, so regular macOS builds
(including the Homebrew formula) can not authenticate with a smartcard when the
server requires NLA. This build enables it:

| Option                | Value                                    |
| --------------------- | ---------------------------------------- |
| `WITH_KRB5`           | `ON`, MIT krb5 from Homebrew with PKINIT |
| `WITH_PKCS11`         | `ON`                                     |
| `WITH_SMARTCARD_PCSC` | `ON`                                     |
| `WITH_RDPEUDP`        | `ON`, experimental UDP transport         |
| `CHANNEL_RDPEAR`      | `OFF`, its tests fail on macOS           |

Only the SDL3 client (`sdl-freerdp`) is built.

## Build

```sh
brew install cmake ninja pkgconf krb5 openssl sdl3 sdl3_ttf ffmpeg \
  jansson jpeg-turbo libusb libfido2 libcbor uriparser
scripts/build-macos-krb5.sh --test --package
```

## Install a prebuilt archive

The archive is not self contained, it links against the Homebrew libraries it
was built with. Install them first:

```sh
brew install krb5 openssl@4 sdl3 sdl3_ttf ffmpeg jansson libusb \
  libfido2 libcbor uriparser
```

Then extract the archive anywhere and remove the quarantine flag macOS sets on
downloads, the binaries are only ad-hoc signed:

```sh
tar xzf freerdp-*-macos-arm64-krb5.tar.gz
xattr -dr com.apple.quarantine freerdp-*-macos-arm64-krb5
freerdp-*-macos-arm64-krb5/bin/sdl-freerdp /buildconfig | tr ' ' '\n' | grep KRB5
```

## Smartcard logon

A PKCS#11 module for the card is required, for example `libykcs11.dylib` from
`brew install yubico-piv-tool` for a YubiKey, or `opensc-pkcs11.so` from
`brew install opensc`.

List the certificates FreeRDP can use:

```sh
sdl-freerdp /list:smartcard:pkcs11-module:/opt/homebrew/lib/libykcs11.dylib
```

Connect:

```sh
sdl-freerdp /v:server.example.com /sec:nla /smartcard-logon \
  /kerberos:pkcs11-module:/opt/homebrew/lib/libykcs11.dylib,pkinit-anchors:FILE:/path/to/domain-ca.pem
```

The KDC has to be reachable and resolvable, either through the DNS SRV records
of the domain or through a `[realms]` section in `krb5.conf` (the file named by
`KRB5_CONFIG`, by default `/etc/krb5.conf`). `pkinit-anchors` is the CA
certificate that issued the certificate of the domain controller.

Add `/log-level:DEBUG` to trace the authentication when it fails.
