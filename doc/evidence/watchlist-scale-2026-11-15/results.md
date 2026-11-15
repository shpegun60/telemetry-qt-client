| Values | Kind | Interval | Cycle (median) | Period achieved | Behind | Exchanges a cycle | Cycles/s | Client processor | GUI lag p95 / max | Frames/s |
|---|---|---|---|---|---|---|---|---|---|---|
| 32 | scalars | 1000 ms | 5 ms | 1000 ms | no | 1 ReadMany | 1.00 | 3.2 % | 1 / 2 ms | 1.1 |
| 32 | scalars | 250 ms | 6 ms | 250 ms | no | 1 ReadMany | 4.00 | 4.4 % | 1 / 4 ms | 4.3 |
| 32 | scalars | continuous | 5 ms | 5 ms | no | 1 ReadMany | 194.67 | 51.4 % | 1 / 4 ms | 127.9 |
| 32 | mixed | 1000 ms | 5 ms | 1000 ms | no | 1 Batch | 1.00 | 3.2 % | 1 / 3 ms | 1.1 |
| 32 | mixed | 250 ms | 5 ms | 250 ms | no | 1 Batch | 4.00 | 6.6 % | 1 / 5 ms | 4.3 |
| 32 | mixed | continuous | 5 ms | 5 ms | no | 1 Batch | 191.59 | 56.9 % | 1 / 4 ms | 124.5 |
| 256 | scalars | 1000 ms | 39 ms | 1000 ms | no | 8 ReadMany | 1.00 | 4.0 % | 1 / 2 ms | 1.1 |
| 256 | scalars | 250 ms | 37 ms | 250 ms | no | 8 ReadMany | 4.00 | 17.1 % | 1 / 4 ms | 4.2 |
| 256 | scalars | continuous | 40 ms | 40 ms | no | 8 ReadMany | 24.87 | 32.2 % | 1 / 4 ms | 25.1 |
| 256 | mixed | 1000 ms | 5 ms | 1000 ms | no | 1 Batch | 1.00 | 5.4 % | 1 / 4 ms | 1.1 |
| 256 | mixed | 250 ms | 4 ms | 250 ms | no | 1 Batch | 4.00 | 9.6 % | 1 / 3 ms | 4.2 |
| 256 | mixed | continuous | 4 ms | 5 ms | no | 1 Batch | 192.15 | 60.8 % | 2 / 4 ms | 125.6 |
| 1024 | scalars | 1000 ms | 158 ms | 1000 ms | no | 32 ReadMany | 1.00 | 8.2 % | 1 / 4 ms | 1.0 |
| 1024 | scalars | 250 ms | 159 ms | 250 ms | no | 32 ReadMany | 4.00 | 24.8 % | 1 / 4 ms | 4.0 |
| 1024 | scalars | continuous | 159 ms | 160 ms | no | 32 ReadMany | 6.20 | 31.5 % | 1 / 4 ms | 6.2 |
| 1024 | mixed | 1000 ms | 44 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 4.3 % | 1 / 2 ms | 1.3 |
| 1024 | mixed | 250 ms | 41 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 13.9 % | 1 / 5 ms | 4.4 |
| 1024 | mixed | continuous | 44 ms | 45 ms | no | 8 ReadMany, 1 Batch | 22.20 | 35.9 % | 1 / 3 ms | 22.2 |
