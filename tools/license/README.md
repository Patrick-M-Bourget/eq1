# License Keys by hand

eq1 checks License Keys offline against the public key in `plugin/LicenseConfig.h` (ADR 0004); the code is plugkit's
`Licensing.h`, and the tool is plugkit's `plugkit_license_tool`. Build it once from the plugkit eq1 pins
(`cmake -S .deps/plugkit-src -B build-license-tool && cmake --build build-license-tool --target plugkit_license_tool`;
it lands under `build-license-tool/tools/license-tool/plugkit_license_tool_artefacts/`). Make the seller's key pair
once with `plugkit_license_tool genkey ~/eq1-keys` and keep `private.key` somewhere safe outside every repository (a
password manager; later the key server's secret, #62): anyone holding it can sign keys, and a key can't be revoked.
Paste the one line of `public.key` into `licensing::publicKey` in `plugin/LicenseConfig.h`; until then eq1 refuses
every key. Sign a key for support or a comp with `plugkit_license_tool sign ~/eq1-keys/private.key eq1 <email> 1`,
check it with `plugkit_license_tool verify ~/eq1-keys/public.key eq1 1 <file>`, and send it as text or saved as
`<name>.eq1license`.
