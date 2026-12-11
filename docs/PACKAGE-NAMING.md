# Fork package naming

Publish Android Auto and VehicleTelemetry as separate releases. Use the same version in the release title, Git tag
(with a leading `v`), archive name, top-level archive directory and version metadata. Publish a `.sha256` file next to
each downloadable package.

| Component | Version pattern | Current release | Package name |
| --- | --- | --- | --- |
| Android Auto with the fork's changes | `X.Y.Z-custom` | `v1.0.1-custom` | `entrynav2-android-auto-1.0.1-custom-armhf.tar` |
| Standalone VehicleTelemetry | `X.Y.Z-telemetry` | `v1.0.1-telemetry` | `entrynav2-vehicle-telemetry-1.0.1-telemetry-armhf.tar` |

Use the `-telemetry-src.tar` ending for a VehicleTelemetry source package. Document chassis codes and supported firmware
in the compatibility notes and release description. Keep them out of tags, version suffixes and archive names.
