# Fork package naming

Use the upstream Android Auto version as `X.Y.Z`. Use `X.Y.Z-custom` for the fork's Android Auto build and base the
`X.Y.Z-telemetry` release on that exact custom tag. Both releases inherit the same navigation changes.

Use the same package version in the release title, Git tag (with a leading `v`), archive name, top-level archive
directory and metadata. The VehicleTelemetry module keeps its own internal version. Publish a `.sha256` file next to
each archive.

| Component | Version pattern | Current release | Package name |
| --- | --- | --- | --- |
| Android Auto with the fork's changes | `X.Y.Z-custom` | `v1.0.0-custom` | `entrynav2-android-auto-1.0.0-custom-armhf.tar` |
| VehicleTelemetry on the custom base | `X.Y.Z-telemetry` | `v1.0.0-telemetry` | `entrynav2-vehicle-telemetry-1.0.0-telemetry-armhf.tar` |

Use the `-telemetry-src.tar` ending for a VehicleTelemetry source package. Document chassis codes and supported firmware
in the compatibility notes and release description. Keep them out of tags, version suffixes and archive names.
