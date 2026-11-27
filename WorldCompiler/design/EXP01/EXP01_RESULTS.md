# EXP-01 results (Phase 1 baseline vs Phase 2/3)
All numbers are from real `-game` sessions on this PC (RTX 4060, 1920x1080, VSync off, no frame cap) driven by the TricityDriveTest harness with physical input blocked. Nothing here is estimated.

## Driving (same paths before and after)
**Baseline (Phase 1 map)**

| scenario | completed | avg/max km/h | avg FPS | 1% low | p99 ms | max ms | hitches >50 ms | draw calls | VRAM MB | RAM peak MB | wall hits | tilt >45° |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| enter_loop_30 | yes | 25.2/30.0 | 257.2 | 117.2 | 6.66 | 118.5 | 2 | 479 | 823 | 1721.99609375 | 0 | no |
| pass_030 | yes | 28.4/30.0 | 277.3 | 151.0 | 5.87 | 17.1 | 0 | 377 | 831 | 1721.99609375 | 0 | no |
| pass_060 | yes | 55.9/59.7 | 275.6 | 138.7 | 6.18 | 15.2 | 0 | 400 | 895 | 1721.99609375 | 0 | no |
| pass_100 | yes | 83.5/98.4 | 234.4 | 89.6 | 7.15 | 72.2 | 2 | 336 | 1023 | 1721.99609375 | 0 | yes |
| pass_120 | yes | 110.8/117.9 | 257.6 | 134.1 | 6.43 | 17.5 | 0 | 330 | 1032 | 1721.99609375 | 0 | no |
| uturn_reenter | **no** | 11.1/29.8 | 265.7 | 169.7 | 5.22 | 11.3 | 0 | 750 | 1032 | 1721.99609375 | 0 | no |

**Final (Phase 2/3, hybrid predictive streaming)**

| scenario | completed | avg/max km/h | avg FPS | 1% low | p99 ms | max ms | hitches >50 ms | draw calls | VRAM MB | RAM peak MB | wall hits | tilt >45° |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| enter_loop_30 | yes | 25.3/30.0 | 275.1 | 188.6 | 4.77 | 46.9 | 0 | 741 | 1216 | 2605.77734375 | 0 | no |
| pass_030 | yes | 28.4/30.0 | 282.1 | 207.2 | 4.51 | 9.9 | 0 | 589 | 1212 | 2667.46875 | 0 | no |
| pass_060 | yes | 48.7/59.5 | 284.4 | 204.9 | 4.47 | 49.6 | 0 | 539 | 1276 | 2742.14453125 | 0 | no |
| pass_100 | yes | 64.8/98.4 | 286.2 | 206.7 | 4.47 | 10.2 | 0 | 484 | 1342 | 2817.01953125 | 0 | no |
| pass_120 | yes | 71.0/117.9 | 286.7 | 197.5 | 4.51 | 16.8 | 0 | 465 | 1342 | 2839.171875 | 0 | no |
| uturn_reenter | **no** | 11.1/29.8 | 255.8 | 190.8 | 4.89 | 10.6 | 0 | 1090 | 1343 | 2900.2890625 | 0 | no |

## Fixed camera views (2 km -> 10 m and market pilot)

| view | FPS before | FPS after | draw calls before | after | triangles before | after | VRAM before | after |
|---|---|---|---|---|---|---|---|---|
| dist_2000m | 330.1 | 314.2 | 157 | 285 | 75986 | 206100 | 673 | 710 |
| dist_1000m | 286.2 | 283.3 | 265 | 411 | 234507 | 290136 | 673 | 774 |
| dist_0800m | 282.9 | 286.2 | 291 | 458 | 236621 | 289749 | 673 | 774 |
| dist_0600m | 288.2 | 280.1 | 274 | 486 | 162177 | 264442 | 673 | 862 |
| dist_0400m | 272.0 | 268.1 | 710 | 1131 | 226111 | 230290 | 707 | 864 |
| dist_0250m | 267.3 | 254.9 | 745 | 1207 | 209155 | 227832 | 712 | 864 |
| dist_0100m | 281.2 | 271.0 | 634 | 736 | 83329 | 116510 | 792 | 864 |
| pilot_coaching_frontage | 294.4 | 288.0 | 537 | 743 | 67635 | 69015 | 824 | 1056 |
| pilot_coaching_verandah | 267.9 | 273.5 | 857 | 1162 | 167316 | 164386 | 825 | 1056 |
| pilot_electronics_row | 294.1 | 291.5 | 608 | 618 | 118727 | 146866 | 825 | 1180 |
| pilot_residential_street | 287.8 | 264.4 | 633 | 1569 | 125558 | 96443 | 825 | 1212 |
| pilot_houses_front | - | 256.9 | - | 1380 | - | 137698 | 0 | 1212 |
| pilot_houses_front_b | - | 262.8 | - | 1448 | - | 170336 | 0 | 1212 |
| pilot_entrance | 271.8 | 252.6 | 750 | 1455 | 159874 | 140660 | 825 | 1213 |
| pilot_aerial | 371.1 | 280.9 | 202 | 1526 | 179569 | 252109 | 825 | 1214 |

## Representation comparison (TricitySector.Mode)

| config | view | FPS | draw calls | triangles | VRAM MB |
|---|---|---|---|---|---|
| hybrid (0) | dist_2000m | 314.2 | 285 | 206100 | 710 |
| hybrid (0) | dist_1000m | 283.3 | 411 | 290136 | 774 |
| hybrid (0) | dist_0600m | 280.1 | 486 | 264442 | 862 |
| hybrid (0) | dist_0400m | 268.1 | 1131 | 230290 | 864 |
| hybrid (0) | dist_0250m | 254.9 | 1207 | 227832 | 864 |
| hybrid (0) | dist_0100m | 271.0 | 736 | 116510 | 864 |
| hybrid (0) | pilot_aerial | 280.9 | 1526 | 252109 | 1214 |
| full detail (1) | dist_2000m | 287.1 | 705 | 204111 | 715 |
| full detail (1) | dist_1000m | 273.9 | 662 | 276359 | 779 |
| full detail (1) | dist_0600m | 255.6 | 1165 | 245465 | 863 |
| full detail (1) | dist_0400m | 267.7 | 1065 | 207259 | 864 |
| full detail (1) | dist_0250m | 253.7 | 1219 | 216304 | 864 |
| full detail (1) | dist_0100m | 270.5 | 736 | 116510 | 864 |
| full detail (1) | pilot_aerial | 283.9 | 1476 | 231287 | 1217 |
| simplified/mid (2) | dist_2000m | 310.0 | 330 | 230957 | 710 |
| simplified/mid (2) | dist_1000m | 285.5 | 342 | 300666 | 774 |
| simplified/mid (2) | dist_0600m | 285.5 | 364 | 267878 | 790 |
| simplified/mid (2) | dist_0400m | 295.2 | 345 | 229149 | 790 |
| simplified/mid (2) | dist_0250m | 280.5 | 368 | 232187 | 790 |
| simplified/mid (2) | dist_0100m | 299.0 | 247 | 143069 | 790 |
| simplified/mid (2) | pilot_aerial | 348.2 | 258 | 251857 | 950 |
| far image shells (3) | dist_2000m | 312.9 | 284 | 200891 | 774 |
| far image shells (3) | dist_1000m | 287.5 | 298 | 288178 | 774 |
| far image shells (3) | dist_0600m | 286.3 | 320 | 254877 | 790 |
| far image shells (3) | dist_0400m | 296.2 | 309 | 234447 | 790 |
| far image shells (3) | dist_0250m | 281.7 | 326 | 221920 | 790 |
| far image shells (3) | dist_0100m | 304.4 | 207 | 131923 | 854 |
| far image shells (3) | pilot_aerial | 348.7 | 216 | 241601 | 950 |

| config | 100 km/h pass: avg FPS | 1% low | max frame ms | hitches >50 ms | draw calls | VRAM MB |
|---|---|---|---|---|---|---|
| hybrid (0) | 286.2 | 206.7 | 10.2 | 0 | 484 | 1342 |
| full detail (1) | 281.6 | 185.5 | 23.9 | 0 | 583 | 1184 |
| simplified/mid (2) | 293.4 | 214.8 | 11.8 | 0 | 315 | 951 |
| far image shells (3) | 293.9 | 202.7 | 20.5 | 0 | 298 | 1014 |

## Streaming behaviour during the drives (from `[TricitySector]` log lines)

| sector | transitions | latency avg s | latency max s | measured loads | frames inside footprint | inside without detail |
|---|---|---|---|---|---|---|
| EXP01_TribuneMarket | 12 | 0.027 | 1.297 | 7 | 87214 | 0 |
| EXP01_Site2 | 17 | 0.043 | 1.017 | 6 | 0 | 0 |

Preload requests (state raised before arrival):

| sector | from -> to | dist to footprint m | speed m/s | predicted time-to-reach s |
|---|---|---|---|---|
| EXP01_TribuneMarket | Unloaded -> Loaded | 653 | 0.3 | 0.0 |
| EXP01_Site2 | Unloaded -> Activated | 139 | 0.3 | 0.0 |
| EXP01_TribuneMarket | Loaded -> Activated | 330 | 8.0 | 41.3 |
| EXP01_Site2 | Unloaded -> Activated | 148 | 0.3 | 0.1 |
| EXP01_TribuneMarket | Loaded -> Activated | 330 | 8.0 | 41.3 |
| EXP01_Site2 | Unloaded -> Activated | 148 | 0.3 | 0.1 |
| EXP01_TribuneMarket | Loaded -> Activated | 330 | 16.3 | 20.3 |
| EXP01_Site2 | Unloaded -> Activated | 148 | 0.3 | 0.1 |
| EXP01_TribuneMarket | Loaded -> Activated | 330 | 27.1 | 26.1 |
| EXP01_Site2 | Unloaded -> Activated | 148 | 0.3 | 0.1 |
| EXP01_TribuneMarket | Loaded -> Activated | 330 | 32.6 | 10.2 |
| EXP01_TribuneMarket | Loaded -> Activated | 104 | 0.3 | 0.1 |
| EXP01_Site2 | Unloaded -> Activated | 264 | 0.3 | 0.1 |

## Screenshots (evidence/)

| view | before | after |
|---|---|---|
| dist_2000m | dist_2000m_before.png | dist_2000m_after.png |
| dist_1000m | dist_1000m_before.png | dist_1000m_after.png |
| dist_0800m | dist_0800m_before.png | dist_0800m_after.png |
| dist_0600m | dist_0600m_before.png | dist_0600m_after.png |
| dist_0400m | dist_0400m_before.png | dist_0400m_after.png |
| dist_0250m | dist_0250m_before.png | dist_0250m_after.png |
| dist_0100m | dist_0100m_before.png | dist_0100m_after.png |
| pilot_coaching_frontage | pilot_coaching_frontage_before.png | pilot_coaching_frontage_after.png |
| pilot_coaching_verandah | pilot_coaching_verandah_before.png | pilot_coaching_verandah_after.png |
| pilot_electronics_row | pilot_electronics_row_before.png | pilot_electronics_row_after.png |
| pilot_houses_front | - | pilot_houses_front_after.png |
| pilot_aerial | pilot_aerial_before.png | pilot_aerial_after.png |
