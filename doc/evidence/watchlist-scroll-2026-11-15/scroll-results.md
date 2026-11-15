| Values | Kind | Interval | Cycle (median) | Period achieved | Behind | Exchanges a cycle | Cycles/s | Client processor | GUI lag p95 / max | Frames/s |
|---|---|---|---|---|---|---|---|---|---|---|
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | 1000 ms | 297 ms | 3000 ms | yes | 32 ReadMany | 0.47 | 90.6 % | 29 / 60 ms | 49.2 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | 1000 ms | 177 ms | 1000 ms | no | 32 ReadMany | 0.80 | 77.5 % | 19 / 47 ms | 54.5 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | 1000 ms | 160 ms | 1000 ms | no | 32 ReadMany | 1.00 | 70.2 % | 7 / 15 ms | 76.9 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | 1000 ms | 87 ms | 1000 ms | no | 32 ReadMany | 1.00 | 55.7 % | 4 / 9 ms | 62.9 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | 250 ms | 123 ms | 250 ms | no | 32 ReadMany | 4.00 | 74.7 % | 6 / 11 ms | 81.5 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | 250 ms | 81 ms | 250 ms | no | 32 ReadMany | 4.00 | 62.7 % | 4 / 10 ms | 64.3 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | 250 ms | 94 ms | 250 ms | no | 32 ReadMany | 4.00 | 72.2 % | 5 / 11 ms | 81.5 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | 250 ms | 133 ms | 500 ms | yes | 32 ReadMany | 3.66 | 80.7 % | 6 / 15 ms | 63.2 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | continuous | 156 ms | 154 ms | no | 32 ReadMany | 5.53 | 98.8 % | 7 / 13 ms | 75.7 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | continuous | 126 ms | 127 ms | no | 32 ReadMany | 7.33 | 99.5 % | 6 / 17 ms | 64.2 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | continuous | 194 ms | 192 ms | no | 32 ReadMany | 3.73 | 99.6 % | 7 / 14 ms | 74.6 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | continuous | 70 ms | 73 ms | no | 32 ReadMany | 11.93 | 97.0 % | 5 / 9 ms | 67.5 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | 1000 ms | 31 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 54.7 % | 6 / 11 ms | 77.5 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | 1000 ms | 99 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 68.6 % | 7 / 16 ms | 62.7 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | 1000 ms | 49 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 82.4 % | 10 / 22 ms | 66.5 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | 1000 ms | 33 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 63.3 % | 5 / 19 ms | 62.5 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | 250 ms | 20 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 69.1 % | 6 / 13 ms | 76.7 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | 250 ms | 35 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 54.1 % | 5 / 10 ms | 64.6 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | 250 ms | 24 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 57.1 % | 6 / 10 ms | 82.2 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | 250 ms | 27 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 53.2 % | 5 / 8 ms | 64.8 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | continuous | 33 ms | 35 ms | no | 8 ReadMany, 1 Batch | 29.06 | 97.9 % | 6 / 11 ms | 88.0 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | continuous | 32 ms | 34 ms | no | 8 ReadMany, 1 Batch | 33.26 | 98.8 % | 5 / 9 ms | 70.7 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | continuous | 79 ms | 80 ms | no | 8 ReadMany, 1 Batch | 16.66 | 97.9 % | 8 / 13 ms | 77.7 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | continuous | 55 ms | 61 ms | no | 8 ReadMany, 1 Batch | 24.20 | 98.8 % | 6 / 11 ms | 66.9 |
