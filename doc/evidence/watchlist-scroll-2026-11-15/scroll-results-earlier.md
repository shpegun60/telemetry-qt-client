| Values | Kind | Interval | Cycle (median) | Period achieved | Behind | Exchanges a cycle | Cycles/s | Client processor | GUI lag p95 / max | Frames/s |
|---|---|---|---|---|---|---|---|---|---|---|
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | 1000 ms | 307 ms | 1000 ms | no | 32 ReadMany | 0.93 | 80.6 % | 8 / 20 ms | 77.3 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | 1000 ms | 191 ms | 1000 ms | no | 32 ReadMany | 1.00 | 51.3 % | 4 / 9 ms | 63.2 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | 1000 ms | 205 ms | 1000 ms | no | 32 ReadMany | 1.00 | 54.8 % | 5 / 9 ms | 76.5 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | 1000 ms | 247 ms | 1000 ms | no | 32 ReadMany | 1.00 | 59.6 % | 5 / 15 ms | 63.0 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | 250 ms | 254 ms | 500 ms | yes | 32 ReadMany | 3.00 | 72.4 % | 6 / 11 ms | 86.2 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | 250 ms | 342 ms | 500 ms | yes | 32 ReadMany | 1.07 | 91.4 % | 17 / 42 ms | 53.9 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | 250 ms | 304 ms | 500 ms | yes | 32 ReadMany | 2.00 | 84.6 % | 7 / 13 ms | 75.5 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | 250 ms | 207 ms | 250 ms | no | 32 ReadMany | 3.87 | 66.2 % | 5 / 11 ms | 65.1 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | continuous | 230 ms | 225 ms | no | 32 ReadMany | 4.47 | 72.7 % | 5 / 11 ms | 81.7 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | continuous | 231 ms | 226 ms | no | 32 ReadMany | 4.53 | 68.0 % | 5 / 8 ms | 65.0 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 320 | continuous | 1067 ms | 1068 ms | no | 32 ReadMany | 0.87 | 99.2 % | 12 / 32 ms | 65.1 |
| 1024 | scalars, 1 scroll passes, cacheBuffer 0 | continuous | 448 ms | 449 ms | no | 32 ReadMany | 2.80 | 86.9 % | 8 / 21 ms | 62.3 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | 1000 ms | 126 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 75.2 % | 7 / 16 ms | 77.4 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | 1000 ms | 186 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 89.2 % | 11 / 27 ms | 60.6 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | 1000 ms | 98 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 66.3 % | 6 / 11 ms | 75.2 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | 1000 ms | 64 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 53.9 % | 4 / 9 ms | 63.3 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | 250 ms | 101 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 61.4 % | 6 / 16 ms | 80.2 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | 250 ms | 64 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 62.7 % | 5 / 10 ms | 63.9 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | 250 ms | 113 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 65.8 % | 6 / 12 ms | 77.8 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | 250 ms | 65 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 65.4 % | 5 / 9 ms | 63.7 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | continuous | 77 ms | 78 ms | no | 8 ReadMany, 1 Batch | 9.60 | 86.7 % | 7 / 20 ms | 76.0 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | continuous | 65 ms | 59 ms | no | 8 ReadMany, 1 Batch | 15.60 | 72.0 % | 4 / 9 ms | 69.1 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 320 | continuous | 125 ms | 127 ms | no | 8 ReadMany, 1 Batch | 12.46 | 85.7 % | 6 / 28 ms | 81.2 |
| 1024 | mixed, 1 scroll passes, cacheBuffer 0 | continuous | 158 ms | 168 ms | no | 8 ReadMany, 1 Batch | 8.73 | 91.6 % | 8 / 20 ms | 64.0 |
