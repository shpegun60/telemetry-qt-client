| Values | Kind | Interval | Cycle (median) | Period achieved | Behind | Exchanges a cycle | Cycles/s | Client processor | GUI lag p95 / max | Frames/s |
|---|---|---|---|---|---|---|---|---|---|---|
| 1024 | scalars, cacheBuffer 320 | 1000 ms | 45 ms | 1000 ms | no | 32 ReadMany | 1.00 | 5.9 % | 1 / 4 ms | 1.3 |
| 1024 | scalars, cacheBuffer 0 | 1000 ms | 57 ms | 1000 ms | no | 32 ReadMany | 1.00 | 6.9 % | 1 / 3 ms | 1.3 |
| 1024 | scalars, cacheBuffer 320 | 250 ms | 52 ms | 250 ms | no | 32 ReadMany | 4.00 | 20.0 % | 1 / 4 ms | 4.4 |
| 1024 | scalars, cacheBuffer 0 | 250 ms | 45 ms | 250 ms | no | 32 ReadMany | 4.00 | 24.7 % | 1 / 6 ms | 4.4 |
| 1024 | scalars, cacheBuffer 320 | continuous | 52 ms | 53 ms | no | 32 ReadMany | 19.67 | 95.4 % | 2 / 4 ms | 20.0 |
| 1024 | scalars, cacheBuffer 0 | continuous | 74 ms | 71 ms | no | 32 ReadMany | 15.00 | 95.8 % | 2 / 6 ms | 15.3 |
| 1024 | mixed, cacheBuffer 320 | 1000 ms | 18 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 6.3 % | 1 / 5 ms | 1.4 |
| 1024 | mixed, cacheBuffer 0 | 1000 ms | 17 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 5.3 % | 1 / 2 ms | 1.5 |
| 1024 | mixed, cacheBuffer 320 | 250 ms | 15 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 10.7 % | 1 / 5 ms | 4.3 |
| 1024 | mixed, cacheBuffer 0 | 250 ms | 12 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 7.9 % | 1 / 3 ms | 4.3 |
| 1024 | mixed, cacheBuffer 320 | continuous | 16 ms | 13 ms | no | 8 ReadMany, 1 Batch | 67.80 | 95.3 % | 2 / 5 ms | 67.8 |
| 1024 | mixed, cacheBuffer 0 | continuous | 17 ms | 15 ms | no | 8 ReadMany, 1 Batch | 59.14 | 94.6 % | 2 / 5 ms | 59.2 |
