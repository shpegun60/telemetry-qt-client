| Values | Kind | Interval | Cycle (median) | Period achieved | Behind | Exchanges a cycle | Cycles/s | Client processor | GUI lag p95 / max | Frames/s |
|---|---|---|---|---|---|---|---|---|---|---|
| 1024 | scalars, cacheBuffer 320 | 1000 ms | 161 ms | 1000 ms | no | 32 ReadMany | 1.00 | 10.1 % | 1 / 7 ms | 1.1 |
| 1024 | scalars, cacheBuffer 0 | 1000 ms | 156 ms | 1000 ms | no | 32 ReadMany | 1.00 | 7.2 % | 1 / 1 ms | 1.0 |
| 1024 | scalars, cacheBuffer 320 | 250 ms | 157 ms | 250 ms | no | 32 ReadMany | 4.00 | 22.4 % | 1 / 4 ms | 4.0 |
| 1024 | scalars, cacheBuffer 0 | 250 ms | 159 ms | 250 ms | no | 32 ReadMany | 4.00 | 17.2 % | 1 / 4 ms | 4.0 |
| 1024 | scalars, cacheBuffer 320 | continuous | 159 ms | 160 ms | no | 32 ReadMany | 6.20 | 30.4 % | 1 / 5 ms | 6.3 |
| 1024 | scalars, cacheBuffer 0 | continuous | 159 ms | 160 ms | no | 32 ReadMany | 6.27 | 27.2 % | 1 / 2 ms | 6.3 |
| 1024 | mixed, cacheBuffer 320 | 1000 ms | 52 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 4.1 % | 0 / 6 ms | 1.3 |
| 1024 | mixed, cacheBuffer 0 | 1000 ms | 42 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 4.2 % | 1 / 3 ms | 1.3 |
| 1024 | mixed, cacheBuffer 320 | 250 ms | 47 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 11.9 % | 1 / 7 ms | 4.3 |
| 1024 | mixed, cacheBuffer 0 | 250 ms | 47 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 14.5 % | 1 / 3 ms | 4.3 |
| 1024 | mixed, cacheBuffer 320 | continuous | 44 ms | 45 ms | no | 8 ReadMany, 1 Batch | 20.47 | 61.6 % | 3 / 9 ms | 20.7 |
| 1024 | mixed, cacheBuffer 0 | continuous | 44 ms | 45 ms | no | 8 ReadMany, 1 Batch | 22.20 | 34.6 % | 1 / 4 ms | 22.2 |
