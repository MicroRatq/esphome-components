# ESPHome Components

Custom ESPHome components adapted for API compatibility with ESPHome 2026.7+.

## Components

| Component | Description | API Fixes |
|-----------|-------------|-----------|
| `ld2450` | HLK-LD2450 mmWave radar sensor | `Select::state` → `current_option()` |
| `haier_ac` | Haier air conditioner IR climate | `ClimateTraits::set_supports_*` → `add_feature_flags()` |
| `miscale_s400` | Mi Scale S400 BLE body scale | — |
| `pm_sensor` | PM2008MZ laser dust sensor | — |

## Usage

```yaml
external_components:
  - source: github://YOUR_USERNAME/esphome-components
    components: [ ld2450, haier_ac, miscale_s400, pm_sensor ]
```

## Source

Adapted from:
- ld2450: [hareeshmu/esphome](https://github.com/hareeshmu/esphome) (branch `ld2450`)
- haier_ac: Local custom component
