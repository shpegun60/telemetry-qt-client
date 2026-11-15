| Values | Kind | Interval | Cycle (median) | Period achieved | Behind | Exchanges a cycle | Cycles/s | Client processor | GUI lag p95 / max | Frames/s |
|---|---|---|---|---|---|---|---|---|---|---|
| 32 | scalars | 1000 ms | 3 ms | 1000 ms | no | 1 ReadMany | 1.00 | 2.6 % | 1 / 2 ms | 1.2 |
| 32 | scalars | 250 ms | 3 ms | 250 ms | no | 1 ReadMany | 4.00 | 7.6 % | 1 / 2 ms | 4.0 |
| 32 | scalars | continuous | 3 ms | 3 ms | no | 1 ReadMany | 268.02 | 96.3 % | 2 / 5 ms | 134.6 |
| 32 | mixed | 1000 ms | 3 ms | 1000 ms | no | 1 Batch | 1.00 | 2.5 % | 1 / 1 ms | 1.0 |
| 32 | mixed | 250 ms | 2 ms | 250 ms | no | 1 Batch | 4.00 | 2.2 % | 1 / 3 ms | 4.1 |
| 32 | mixed | continuous | 2 ms | 2 ms | no | 1 Batch | 318.65 | 99.3 % | 2 / 4 ms | 140.1 |
| 256 | scalars | 1000 ms | 15 ms | 1000 ms | no | 8 ReadMany | 1.00 | 4.2 % | 1 / 3 ms | 1.3 |
| 256 | scalars | 250 ms | 12 ms | 250 ms | no | 8 ReadMany | 4.00 | 8.6 % | 1 / 6 ms | 4.4 |
| 256 | scalars | continuous | 13 ms | 13 ms | no | 8 ReadMany | 73.47 | 97.3 % | 2 / 5 ms | 73.5 |
| 256 | mixed | 1000 ms | 3 ms | 1000 ms | no | 1 Batch | 1.00 | 3.0 % | 1 / 6 ms | 1.0 |
| 256 | mixed | 250 ms | 3 ms | 250 ms | no | 1 Batch | 4.00 | 8.1 % | 1 / 4 ms | 4.1 |
| 256 | mixed | continuous | 2 ms | 3 ms | no | 1 Batch | 278.29 | 98.1 % | 2 / 5 ms | 135.4 |
| 1024 | scalars | 1000 ms | 44 ms | 1000 ms | no | 32 ReadMany | 1.00 | 8.1 % | 1 / 5 ms | 1.3 |
| 1024 | scalars | 250 ms | 43 ms | 250 ms | no | 32 ReadMany | 4.00 | 18.4 % | 1 / 3 ms | 4.3 |
| 1024 | scalars | continuous | 45 ms | 46 ms | no | 32 ReadMany | 23.47 | 95.6 % | 2 / 4 ms | 23.7 |
| 1024 | mixed | 1000 ms | 13 ms | 1000 ms | no | 8 ReadMany, 1 Batch | 1.00 | 3.5 % | 1 / 4 ms | 1.2 |
| 1024 | mixed | 250 ms | 15 ms | 250 ms | no | 8 ReadMany, 1 Batch | 4.00 | 6.8 % | 1 / 3 ms | 4.3 |
| 1024 | mixed | continuous | 14 ms | 15 ms | no | 8 ReadMany, 1 Batch | 69.54 | 97.8 % | 2 / 5 ms | 69.5 |
| 4096 | scalars | 1000 ms | 163 ms | 1000 ms | no | 128 ReadMany | 1.00 | 17.9 % | 1 / 3 ms | 1.1 |
| 4096 | scalars | 250 ms | 161 ms | 250 ms | no | 128 ReadMany | 4.00 | 64.8 % | 1 / 4 ms | 4.3 |
| 4096 | scalars | continuous | 163 ms | 165 ms | no | 128 ReadMany | 6.07 | 95.6 % | 2 / 4 ms | 6.1 |
| 4096 | mixed | 1000 ms | 145 ms | 1000 ms | no | 104 ReadMany, 1 Batch | 1.00 | 14.9 % | 1 / 4 ms | 1.1 |
| 4096 | mixed | 250 ms | 151 ms | 250 ms | no | 104 ReadMany, 1 Batch | 4.00 | 60.9 % | 1 / 4 ms | 4.1 |
| 4096 | mixed | continuous | 147 ms | 146 ms | no | 104 ReadMany, 1 Batch | 6.60 | 95.9 % | 2 / 4 ms | 6.6 |
| 8192 | scalars | 1000 ms | 371 ms | 1000 ms | no | 256 ReadMany | 1.00 | 35.1 % | 1 / 6 ms | 1.1 |
| 8192 | scalars | 250 ms | 385 ms | 500 ms | yes | 256 ReadMany | 1.80 | 79.7 % | 2 / 9 ms | 2.6 |
| 8192 | scalars | continuous | 340 ms | 347 ms | no | 256 ReadMany | 2.73 | 96.8 % | 2 / 8 ms | 3.2 |
| 8192 | mixed | 1000 ms | 337 ms | 1000 ms | no | 232 ReadMany, 1 Batch | 1.00 | 35.0 % | 1 / 5 ms | 1.2 |
| 8192 | mixed | 250 ms | 316 ms | 500 ms | yes | 232 ReadMany, 1 Batch | 2.00 | 66.3 % | 1 / 7 ms | 2.3 |
| 8192 | mixed | continuous | 326 ms | 333 ms | no | 232 ReadMany, 1 Batch | 3.07 | 96.7 % | 2 / 7 ms | 3.5 |
