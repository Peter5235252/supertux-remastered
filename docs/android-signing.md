# Android release signing

CI (`.github/workflows/android.yml`) signs the rolling `test-build` APKs with a
persistent key stored in GitHub secrets. Android only upgrades an installed app
in place if the new APK has the same signing key and a higher `versionCode`.
CI sets `versionCode = 1000 + github.run_number` and `versionName =
<tag>-<short sha>`.

If the secrets are missing (forks, or before setup), CI signs with an ephemeral
key, prints a `::warning::`, uploads the APKs as `Ephemeral-key SuperTux APK *`
artifacts, and skips publishing to the `test-build` release.

## Secrets

| Secret | Content |
| --- | --- |
| `ANDROID_KEYSTORE_BASE64` | base64 of the PKCS12 keystore file |
| `ANDROID_KEYSTORE_PASSWORD` | keystore password |
| `ANDROID_KEY_ALIAS` | key alias, e.g. `supertux` |
| `ANDROID_KEY_PASSWORD` | key password (same as the keystore password for PKCS12) |

## One-time setup (run on your own machine, never in CI)

```sh
# 1. Generate the key. Pick a strong password when prompted, keep it in a password manager.
keytool -genkeypair -v -keystore supertux-release.p12 -storetype PKCS12 \
  -alias supertux -keyalg RSA -keysize 4096 -validity 36500 \
  -dname "CN=SuperTux Remastered"

# 2. Check it.
keytool -list -v -keystore supertux-release.p12

# 3. Base64 encode (single line).
base64 -w0 supertux-release.p12 > supertux-release.p12.b64      # Linux
# base64 -i supertux-release.p12 | tr -d '\n' > supertux-release.p12.b64   # macOS

# 4. Add the secrets (GitHub UI: Settings > Secrets and variables > Actions, or gh):
gh secret set ANDROID_KEYSTORE_BASE64 -R Peter5235252/supertux-remastered < supertux-release.p12.b64
gh secret set ANDROID_KEYSTORE_PASSWORD -R Peter5235252/supertux-remastered   # prompts for the value
gh secret set ANDROID_KEY_ALIAS -R Peter5235252/supertux-remastered --body supertux
gh secret set ANDROID_KEY_PASSWORD -R Peter5235252/supertux-remastered        # prompts; same as store password

# 5. Delete the .b64 copy. Keep the .p12 only in your backups (below), not in the repo.
shred -u supertux-release.p12.b64 2>/dev/null || rm -f supertux-release.p12.b64
```

Never commit the keystore or the base64 file. Run the Android workflow on
`main`; the log's `apksigner verify --print-certs` output shows the certificate
fingerprint, which should stay identical across builds.

## Backing up the key

Losing the keystore or password means no APK can ever upgrade existing installs
again; users would have to uninstall and lose local data. Keep at least two
copies of `supertux-release.p12` in separate places (for example an encrypted
password-manager attachment and an encrypted offline drive), and store the
password and alias separately in the password manager. Record the SHA-256
fingerprint (`keytool -list -v -keystore supertux-release.p12`) so you can
confirm a restored key is the right one. GitHub secrets cannot be read back, so
they are not a backup.

## Migrating from the old throwaway-key builds

Builds published before this change were signed with a different key each run.
Users on those builds must uninstall once (Android reports
`INSTALL_FAILED_UPDATE_INCOMPATIBLE`) and install the first persistent-key
build. Every later build upgrades in place and keeps saves. The website USB
installer explains this when it sees that error.

## Local builds

No secrets are needed. `./gradlew assembleRelease` produces an unsigned APK with
`versionCode` 7 unless you pass `-PversionCode=N -PversionName=X`. Sign it with
`apksigner` and your own key if you want to install it.
